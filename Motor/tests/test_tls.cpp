// Pruebas del cliente TLS del núcleo contra un servidor Mbed TLS en memoria.
#include "kairos/kairos.h"
#include "ca_prueba.h"
#include "claves_prueba.h"

#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>
#include <psa/crypto.h>

#include <cstdio>
#include <cstring>
#include <deque>
#include <string>

static int failures = 0;
#define CHECK(cond)                                                       \
    do {                                                                  \
        if (!(cond)) {                                                    \
            std::printf("FALLA %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                   \
        }                                                                 \
    } while (0)

namespace {

const char* kHost = "pruebas.kairos.invalid";

struct Link {
    std::deque<uint8_t> to_server;
    std::deque<uint8_t> to_client;
    bool client_send_fails = false;
};

int pop(std::deque<uint8_t>& q, uint8_t* data, size_t len) {
    size_t n = 0;
    while (n < len && !q.empty()) {
        data[n++] = q.front();
        q.pop_front();
    }
    return static_cast<int>(n);
}

int client_send(void* user, const uint8_t* data, size_t len) {
    auto* l = static_cast<Link*>(user);
    if (l->client_send_fails) return -1;
    l->to_server.insert(l->to_server.end(), data, data + len);
    return static_cast<int>(len);
}
int client_recv(void* user, uint8_t* data, size_t len) {
    return pop(static_cast<Link*>(user)->to_client, data, len);  // 0 = sin datos todavía
}
int server_send(void* user, const unsigned char* data, size_t len) {
    auto* l = static_cast<Link*>(user);
    l->to_client.insert(l->to_client.end(), data, data + len);
    return static_cast<int>(len);
}
int server_recv(void* user, unsigned char* data, size_t len) {
    const int n = pop(static_cast<Link*>(user)->to_server, data, len);
    return n > 0 ? n : MBEDTLS_ERR_SSL_WANT_READ;
}

struct Server {
    mbedtls_x509_crt crt;
    mbedtls_pk_context key;
    mbedtls_ssl_config conf;
    mbedtls_ssl_context ssl;
    bool ok = false;

    Server(const char* cert_pem, size_t cert_len, const char* key_pem, size_t key_len, Link* link,
           mbedtls_ssl_protocol_version max_version) {
        mbedtls_x509_crt_init(&crt);
        mbedtls_pk_init(&key);
        mbedtls_ssl_config_init(&conf);
        mbedtls_ssl_init(&ssl);
        ok = mbedtls_x509_crt_parse(&crt, reinterpret_cast<const unsigned char*>(cert_pem), cert_len) == 0 &&
             mbedtls_pk_parse_key(&key, reinterpret_cast<const unsigned char*>(key_pem), key_len, nullptr, 0) == 0 &&
             mbedtls_ssl_config_defaults(&conf, MBEDTLS_SSL_IS_SERVER, MBEDTLS_SSL_TRANSPORT_STREAM,
                                         MBEDTLS_SSL_PRESET_DEFAULT) == 0;
        if (ok) {
            mbedtls_ssl_conf_min_tls_version(&conf, MBEDTLS_SSL_VERSION_TLS1_2);
            mbedtls_ssl_conf_max_tls_version(&conf, max_version);
            ok = mbedtls_ssl_conf_own_cert(&conf, &crt, &key) == 0 && mbedtls_ssl_setup(&ssl, &conf) == 0;
        }
        mbedtls_ssl_set_bio(&ssl, link, server_send, server_recv, nullptr);
    }
    ~Server() {
        mbedtls_ssl_free(&ssl);
        mbedtls_ssl_config_free(&conf);
        mbedtls_pk_free(&key);
        mbedtls_x509_crt_free(&crt);
    }
};

// Avanza ambos extremos hasta que el cliente termina o falla.
kr_status run_handshake(kr_tls* client, Server& server) {
    kr_status c = KR_WANT_IO;
    for (int i = 0; i < 100 && c == KR_WANT_IO; ++i) {
        c = kr_tls_handshake(client);
        (void)mbedtls_ssl_handshake(&server.ssl);
    }
    return c;
}

void test_valid_server() {
    Link link;
    Server server(kPrueba_valido_CERT, sizeof kPrueba_valido_CERT, kPrueba_valido_KEY, sizeof kPrueba_valido_KEY,
                  &link, MBEDTLS_SSL_VERSION_TLS1_3);
    CHECK(server.ok);
    kr_tls* client = nullptr;
    CHECK(kr_tls_client_new(kHost, kPrueba_valido_PIN, client_send, client_recv, &link, &client) == KR_OK);
    if (client == nullptr) return;

    size_t n = 0;
    const uint8_t early[] = {1};
    CHECK(kr_tls_write(client, early, 1, &n) == KR_ERR_TLS);  // nada viaja antes del handshake

    CHECK(run_handshake(client, server) == KR_OK);
    CHECK(mbedtls_ssl_get_version_number(&server.ssl) == MBEDTLS_SSL_VERSION_TLS1_3);

    const std::string hello = "hola kairos";
    CHECK(kr_tls_write(client, reinterpret_cast<const uint8_t*>(hello.data()), hello.size(), &n) == KR_OK);
    CHECK(n == hello.size());
    unsigned char sbuf[64] = {};
    int got = MBEDTLS_ERR_SSL_WANT_READ;
    for (int i = 0; i < 10 && (got == MBEDTLS_ERR_SSL_WANT_READ || got == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET);
         ++i) {
        got = mbedtls_ssl_read(&server.ssl, sbuf, sizeof sbuf);
    }
    CHECK(got == static_cast<int>(hello.size()) && std::memcmp(sbuf, hello.data(), hello.size()) == 0);

    const char reply[] = "listo";
    CHECK(mbedtls_ssl_write(&server.ssl, reinterpret_cast<const unsigned char*>(reply), 5) == 5);
    uint8_t cbuf[64] = {};
    kr_status r = KR_WANT_IO;
    for (int i = 0; i < 10 && r == KR_WANT_IO; ++i) r = kr_tls_read(client, cbuf, sizeof cbuf, &n);
    CHECK(r == KR_OK && n == 5 && std::memcmp(cbuf, reply, 5) == 0);

    CHECK(mbedtls_ssl_close_notify(&server.ssl) == 0);
    r = kr_tls_read(client, cbuf, sizeof cbuf, &n);
    CHECK(r == KR_CLOSED);
    kr_tls_free(client);
    std::printf("TLS 1.3 con clave fijada: correcto\n");
}

void test_impostor_rejected() {
    Link link;
    Server server(kPrueba_impostor_CERT, sizeof kPrueba_impostor_CERT, kPrueba_impostor_KEY,
                  sizeof kPrueba_impostor_KEY, &link, MBEDTLS_SSL_VERSION_TLS1_3);
    CHECK(server.ok);
    kr_tls* client = nullptr;
    CHECK(kr_tls_client_new(kHost, kPrueba_valido_PIN, client_send, client_recv, &link, &client) == KR_OK);
    if (client == nullptr) return;
    CHECK(run_handshake(client, server) == KR_ERR_PIN);
    size_t n = 0;
    const uint8_t data[] = {1};
    CHECK(kr_tls_write(client, data, 1, &n) == KR_ERR_TLS && n == 0);
    kr_tls_free(client);
    std::printf("servidor impostor rechazado\n");
}

void test_tls12_rejected() {
    Link link;
    Server server(kPrueba_valido_CERT, sizeof kPrueba_valido_CERT, kPrueba_valido_KEY, sizeof kPrueba_valido_KEY,
                  &link, MBEDTLS_SSL_VERSION_TLS1_2);
    CHECK(server.ok);
    kr_tls* client = nullptr;
    CHECK(kr_tls_client_new(kHost, kPrueba_valido_PIN, client_send, client_recv, &link, &client) == KR_OK);
    if (client == nullptr) return;
    CHECK(run_handshake(client, server) == KR_ERR_TLS);
    kr_tls_free(client);
    std::printf("servidor solo TLS 1.2 rechazado\n");
}

void test_transport_error() {
    Link link;
    link.client_send_fails = true;
    kr_tls* client = nullptr;
    CHECK(kr_tls_client_new(kHost, kPrueba_valido_PIN, client_send, client_recv, &link, &client) == KR_OK);
    if (client == nullptr) return;
    CHECK(kr_tls_handshake(client) == KR_ERR_IO);
    kr_tls_free(client);
}

void test_arguments() {
    Link link;
    kr_tls* client = reinterpret_cast<kr_tls*>(&link);
    CHECK(kr_tls_client_new(kHost, kPrueba_valido_PIN, client_send, client_recv, &link, nullptr) == KR_ERR_ARGUMENT);
    CHECK(kr_tls_client_new(nullptr, kPrueba_valido_PIN, client_send, client_recv, &link, &client) == KR_ERR_ARGUMENT);
    CHECK(client == nullptr);
    CHECK(kr_tls_client_new("", kPrueba_valido_PIN, client_send, client_recv, &link, &client) == KR_ERR_ARGUMENT);
    CHECK(kr_tls_client_new(kHost, nullptr, client_send, client_recv, &link, &client) == KR_ERR_ARGUMENT);
    CHECK(kr_tls_client_new(kHost, kPrueba_valido_PIN, nullptr, client_recv, &link, &client) == KR_ERR_ARGUMENT);
    CHECK(kr_tls_handshake(nullptr) == KR_ERR_ARGUMENT);
    kr_tls_free(nullptr);
}

// ---- Modo de autoridades (panel web) -----------------------------------------

kr_status ca_handshake(const char* host, const char* ca, const char* cert, size_t cert_len, const char* key,
                       size_t key_len, mbedtls_ssl_protocol_version max_version, bool exchange = false) {
    Link link;
    Server server(cert, cert_len, key, key_len, &link, max_version);
    CHECK(server.ok);
    kr_tls* client = nullptr;
    const kr_status created = kr_tls_client_new_ca(host, ca, client_send, client_recv, &link, &client);
    CHECK(created == KR_OK);
    if (client == nullptr) return created;
    const kr_status st = run_handshake(client, server);
    if (st == KR_OK && exchange) {
        size_t n = 0;
        const char req[] = "GET / HTTP/1.0";
        CHECK(kr_tls_write(client, reinterpret_cast<const uint8_t*>(req), sizeof req - 1, &n) == KR_OK);
        unsigned char sbuf[64] = {};
        int got = MBEDTLS_ERR_SSL_WANT_READ;
        for (int i = 0; i < 10 && got < 0; ++i) got = mbedtls_ssl_read(&server.ssl, sbuf, sizeof sbuf);
        CHECK(got == static_cast<int>(sizeof req - 1));
    }
    if (st != KR_OK) {
        size_t n = 0;
        const uint8_t data[] = {1};
        CHECK(kr_tls_write(client, data, 1, &n) == KR_ERR_TLS && n == 0);  // nada viaja sin validar
    }
    kr_tls_free(client);
    return st;
}

void test_ca_mode() {
    const auto v13 = MBEDTLS_SSL_VERSION_TLS1_3;
    // Cadena EC válida.
    CHECK(ca_handshake(kHost, kCaPrueba_raiz_ec, kCaPrueba_hoja_ec, sizeof kCaPrueba_hoja_ec, kCaPrueba_hoja_ec_KEY,
                       sizeof kCaPrueba_hoja_ec_KEY, v13, true) == KR_OK);
    // Cadena RSA con intermedio (como Let's Encrypt R10/R11 bajo ISRG Root X1).
    CHECK(ca_handshake(kHost, kCaPrueba_raiz_rsa, kCaPrueba_cadena_rsa, sizeof kCaPrueba_cadena_rsa,
                       kCaPrueba_hoja_rsa_KEY, sizeof kCaPrueba_hoja_rsa_KEY, v13, true) == KR_OK);
    // Varias raíces en el mismo PEM.
    const std::string ambas = std::string(kCaPrueba_raiz_rsa) + kCaPrueba_raiz_ec;
    CHECK(ca_handshake(kHost, ambas.c_str(), kCaPrueba_hoja_ec, sizeof kCaPrueba_hoja_ec, kCaPrueba_hoja_ec_KEY,
                       sizeof kCaPrueba_hoja_ec_KEY, v13) == KR_OK);
    std::printf("TLS 1.3 con autoridades propias: cadenas EC y RSA válidas\n");

    // Nombre distinto del certificado.
    CHECK(ca_handshake("otro.kairos.invalid", kCaPrueba_raiz_ec, kCaPrueba_hoja_ec, sizeof kCaPrueba_hoja_ec,
                       kCaPrueba_hoja_ec_KEY, sizeof kCaPrueba_hoja_ec_KEY, v13) == KR_ERR_CERT);
    // Certificado vencido (misma clave que la hoja válida).
    CHECK(ca_handshake(kHost, kCaPrueba_raiz_ec, kCaPrueba_vencido_ec, sizeof kCaPrueba_vencido_ec,
                       kCaPrueba_hoja_ec_KEY, sizeof kCaPrueba_hoja_ec_KEY, v13) == KR_ERR_CERT);
    // Autoridad desconocida y certificado autofirmado.
    CHECK(ca_handshake(kHost, kCaPrueba_raiz_rsa, kCaPrueba_hoja_ec, sizeof kCaPrueba_hoja_ec, kCaPrueba_hoja_ec_KEY,
                       sizeof kCaPrueba_hoja_ec_KEY, v13) == KR_ERR_CERT);
    CHECK(ca_handshake(kHost, kCaPrueba_raiz_ec, kPrueba_valido_CERT, sizeof kPrueba_valido_CERT, kPrueba_valido_KEY,
                       sizeof kPrueba_valido_KEY, v13) == KR_ERR_CERT);
    // Sin el intermedio la cadena RSA no se puede armar.
    const char* fin_hoja = std::strstr(kCaPrueba_cadena_rsa, "-----END CERTIFICATE-----");
    const std::string solo_hoja(kCaPrueba_cadena_rsa, static_cast<size_t>(fin_hoja - kCaPrueba_cadena_rsa) + 26);
    CHECK(ca_handshake(kHost, kCaPrueba_raiz_rsa, solo_hoja.c_str(), solo_hoja.size() + 1, kCaPrueba_hoja_rsa_KEY,
                       sizeof kCaPrueba_hoja_rsa_KEY, v13) == KR_ERR_CERT);
    // Servidor solo TLS 1.2.
    CHECK(ca_handshake(kHost, kCaPrueba_raiz_ec, kCaPrueba_hoja_ec, sizeof kCaPrueba_hoja_ec, kCaPrueba_hoja_ec_KEY,
                       sizeof kCaPrueba_hoja_ec_KEY, MBEDTLS_SSL_VERSION_TLS1_2) == KR_ERR_TLS);
    std::printf("nombre distinto, vencido, autoridad desconocida y TLS 1.2 rechazados\n");

    Link link;
    kr_tls* client = reinterpret_cast<kr_tls*>(&link);
    CHECK(kr_tls_client_new_ca(kHost, kCaPrueba_raiz_ec, client_send, client_recv, &link, nullptr) == KR_ERR_ARGUMENT);
    CHECK(kr_tls_client_new_ca(kHost, nullptr, client_send, client_recv, &link, &client) == KR_ERR_ARGUMENT);
    CHECK(client == nullptr);
    CHECK(kr_tls_client_new_ca(kHost, "", client_send, client_recv, &link, &client) == KR_ERR_ARGUMENT);
    CHECK(kr_tls_client_new_ca(kHost, "no es un PEM", client_send, client_recv, &link, &client) == KR_ERR_ARGUMENT);
    const std::string medio_roto = std::string(kCaPrueba_raiz_ec) + "-----BEGIN CERTIFICATE-----\nAAAA\n-----END CERTIFICATE-----\n";
    CHECK(kr_tls_client_new_ca(kHost, medio_roto.c_str(), client_send, client_recv, &link, &client) == KR_ERR_ARGUMENT);
    CHECK(kr_tls_client_new_ca(nullptr, kCaPrueba_raiz_ec, client_send, client_recv, &link, &client) == KR_ERR_ARGUMENT);
    CHECK(kr_tls_client_new_ca(kHost, kCaPrueba_raiz_ec, client_send, nullptr, &link, &client) == KR_ERR_ARGUMENT);
    CHECK(client == nullptr);
}

}  // namespace

int main() {
    if (psa_crypto_init() != PSA_SUCCESS) {
        std::printf("FALLA: psa_crypto_init\n");
        return 1;
    }
    test_valid_server();
    test_impostor_rejected();
    test_tls12_rejected();
    test_transport_error();
    test_arguments();
    test_ca_mode();
    if (failures == 0) std::printf("OK: todas las pruebas de TLS\n");
    return failures == 0 ? 0 : 1;
}
