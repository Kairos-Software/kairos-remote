// Cliente TLS 1.3 con fijación de la clave pública del servidor (Mbed TLS 4.1 LTS).
//
// Modelo de confianza: la aplicación trae compilado el SHA-256 de la clave pública
// (SubjectPublicKeyInfo DER) del servicio Kairos. No se consultan autoridades
// certificadoras ni el almacén de Windows 7, que suele estar desactualizado.
//
// Cuidado: con MBEDTLS_SSL_VERIFY_OPTIONAL, Mbed TLS convierte
// MBEDTLS_ERR_X509_CERT_VERIFY_FAILED en éxito. Por eso el callback devuelve un error
// fatal y, además, la clave se comprueba otra vez al terminar el handshake.
#include "kairos/kairos.h"

#include <mbedtls/error.h>
#include <mbedtls/platform_util.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>
#include <psa/crypto.h>

#include <cstring>
#include <new>

struct kr_tls {
    mbedtls_ssl_config conf;
    mbedtls_ssl_context ssl;
    kr_send_fn send = nullptr;
    kr_recv_fn recv = nullptr;
    void* user = nullptr;
    uint8_t pin[KR_KEY_PIN_SIZE] = {};
    bool pin_seen = false;     // el callback vio la clave fijada en el certificado del servidor
    bool pin_failed = false;
    bool io_failed = false;
    bool established = false;
};

namespace {

bool same_bytes(const uint8_t* a, const uint8_t* b, size_t n) {
    uint8_t diff = 0;  // tiempo constante
    for (size_t i = 0; i < n; ++i) diff |= static_cast<uint8_t>(a[i] ^ b[i]);
    return diff == 0;
}

bool key_matches(const kr_tls* t, const mbedtls_x509_crt* crt) {
    if (crt == nullptr || crt->pk_raw.p == nullptr || crt->pk_raw.len == 0) return false;
    uint8_t hash[KR_KEY_PIN_SIZE];
    size_t hash_len = 0;
    if (psa_hash_compute(PSA_ALG_SHA_256, crt->pk_raw.p, crt->pk_raw.len, hash, sizeof hash, &hash_len) !=
            PSA_SUCCESS ||
        hash_len != sizeof hash) {
        return false;
    }
    return same_bytes(hash, t->pin, sizeof hash);
}

int verify_pin(void* ctx, mbedtls_x509_crt* crt, int depth, uint32_t* flags) {
    auto* t = static_cast<kr_tls*>(ctx);
    if (depth == 0) {
        if (!key_matches(t, crt)) {
            t->pin_failed = true;
            return MBEDTLS_ERR_X509_FATAL_ERROR;  // fatal: corta el handshake también en modo OPTIONAL
        }
        t->pin_seen = true;
    }
    // La clave fijada reemplaza a la cadena de autoridades: se ignoran sus indicadores.
    *flags = 0;
    return 0;
}

int bio_send(void* ctx, const unsigned char* buf, size_t len) {
    auto* t = static_cast<kr_tls*>(ctx);
    const int n = t->send(t->user, buf, len);
    if (n > 0 && static_cast<size_t>(n) <= len) return n;
    if (n == KR_IO_WOULD_BLOCK) return MBEDTLS_ERR_SSL_WANT_WRITE;
    t->io_failed = true;
    return MBEDTLS_ERR_SSL_INTERNAL_ERROR;
}

int bio_recv(void* ctx, unsigned char* buf, size_t len) {
    auto* t = static_cast<kr_tls*>(ctx);
    const int n = t->recv(t->user, buf, len);
    if (n > 0 && static_cast<size_t>(n) <= len) return n;
    if (n == KR_IO_WOULD_BLOCK) return MBEDTLS_ERR_SSL_WANT_READ;
    t->io_failed = true;
    return MBEDTLS_ERR_SSL_INTERNAL_ERROR;
}

kr_status map_error(const kr_tls* t, int ret) {
    if (ret == MBEDTLS_ERR_SSL_WANT_READ || ret == MBEDTLS_ERR_SSL_WANT_WRITE) return KR_WANT_IO;
    if (t->pin_failed) return KR_ERR_PIN;
    if (t->io_failed) return KR_ERR_IO;
    return KR_ERR_TLS;
}

}  // namespace

extern "C" kr_status kr_tls_client_new(const char* server_name, const uint8_t server_key_sha256[KR_KEY_PIN_SIZE],
                                       kr_send_fn send, kr_recv_fn recv, void* user, kr_tls** out) {
    if (out == nullptr) return KR_ERR_ARGUMENT;
    *out = nullptr;
    if (server_name == nullptr || server_name[0] == '\0' || server_key_sha256 == nullptr || send == nullptr ||
        recv == nullptr) {
        return KR_ERR_ARGUMENT;
    }
    if (psa_crypto_init() != PSA_SUCCESS) return KR_ERR_TLS;  // idempotente

    auto* t = new (std::nothrow) kr_tls();
    if (t == nullptr) return KR_ERR_SYSTEM;
    mbedtls_ssl_config_init(&t->conf);
    mbedtls_ssl_init(&t->ssl);
    t->send = send;
    t->recv = recv;
    t->user = user;
    std::memcpy(t->pin, server_key_sha256, KR_KEY_PIN_SIZE);

    int ret = mbedtls_ssl_config_defaults(&t->conf, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM,
                                          MBEDTLS_SSL_PRESET_DEFAULT);
    if (ret == 0) {
        mbedtls_ssl_conf_min_tls_version(&t->conf, MBEDTLS_SSL_VERSION_TLS1_3);
        mbedtls_ssl_conf_max_tls_version(&t->conf, MBEDTLS_SSL_VERSION_TLS1_3);
        mbedtls_ssl_conf_authmode(&t->conf, MBEDTLS_SSL_VERIFY_OPTIONAL);
        mbedtls_ssl_conf_verify(&t->conf, verify_pin, t);
        ret = mbedtls_ssl_setup(&t->ssl, &t->conf);
    }
    if (ret == 0) ret = mbedtls_ssl_set_hostname(&t->ssl, server_name);
    if (ret != 0) {
        kr_tls_free(t);
        return KR_ERR_TLS;
    }
    mbedtls_ssl_set_bio(&t->ssl, t, bio_send, bio_recv, nullptr);
    *out = t;
    return KR_OK;
}

extern "C" kr_status kr_tls_handshake(kr_tls* t) {
    if (t == nullptr) return KR_ERR_ARGUMENT;
    if (t->established) return KR_OK;
    const int ret = mbedtls_ssl_handshake(&t->ssl);
    if (ret != 0) return map_error(t, ret);
    // Segunda comprobación, independiente del callback.
    if (!t->pin_seen || !key_matches(t, mbedtls_ssl_get_peer_cert(&t->ssl))) {
        t->pin_failed = true;
        return KR_ERR_PIN;
    }
    t->established = true;
    return KR_OK;
}

extern "C" kr_status kr_tls_write(kr_tls* t, const uint8_t* data, size_t len, size_t* written) {
    if (t == nullptr || written == nullptr || (data == nullptr && len != 0)) return KR_ERR_ARGUMENT;
    *written = 0;
    if (!t->established) return KR_ERR_TLS;
    if (len == 0) return KR_OK;
    const int ret = mbedtls_ssl_write(&t->ssl, data, len);
    if (ret < 0) return map_error(t, ret);
    *written = static_cast<size_t>(ret);
    return KR_OK;
}

extern "C" kr_status kr_tls_read(kr_tls* t, uint8_t* data, size_t len, size_t* received) {
    if (t == nullptr || received == nullptr || data == nullptr || len == 0) return KR_ERR_ARGUMENT;
    *received = 0;
    if (!t->established) return KR_ERR_TLS;
    for (;;) {
        const int ret = mbedtls_ssl_read(&t->ssl, data, len);
        if (ret > 0) {
            *received = static_cast<size_t>(ret);
            return KR_OK;
        }
        if (ret == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET) continue;  // mensaje interno de TLS 1.3
        if (ret == 0 || ret == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY) return KR_CLOSED;
        return map_error(t, ret);
    }
}

extern "C" void kr_tls_free(kr_tls* t) {
    if (t == nullptr) return;
    if (t->established && !t->io_failed) (void)mbedtls_ssl_close_notify(&t->ssl);
    mbedtls_ssl_free(&t->ssl);
    mbedtls_ssl_config_free(&t->conf);
    mbedtls_platform_zeroize(t->pin, sizeof t->pin);
    delete t;
}
