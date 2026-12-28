#include "kairos/kairos.h"
#include "utf8.h"

#include <psa/crypto.h>
#include <cstdio>

extern "C" kr_status kr_access_proof(const char* password_utf8, size_t size, uint32_t target_code, uint8_t out[32]) {
    const auto* bytes = reinterpret_cast<const uint8_t*>(password_utf8);
    if (!out || !size || size > 128 || !valid_utf8(bytes, size) ||
        target_code < 100000000u || target_code > 999999999u) return KR_ERR_ARGUMENT;
    char salt[48];
    const int n = std::snprintf(salt, sizeof salt, "kairos-remote/acceso/v1/%u", target_code);
    if (n <= 0 || static_cast<size_t>(n) >= sizeof salt || psa_crypto_init() != PSA_SUCCESS) return KR_ERR_SYSTEM;
    psa_key_derivation_operation_t op = PSA_KEY_DERIVATION_OPERATION_INIT;
    const bool ok = psa_key_derivation_setup(&op, PSA_ALG_PBKDF2_HMAC(PSA_ALG_SHA_256)) == PSA_SUCCESS &&
        psa_key_derivation_input_integer(&op, PSA_KEY_DERIVATION_INPUT_COST, 100000) == PSA_SUCCESS &&
        psa_key_derivation_input_bytes(&op, PSA_KEY_DERIVATION_INPUT_SALT,
            reinterpret_cast<const uint8_t*>(salt), static_cast<size_t>(n)) == PSA_SUCCESS &&
        psa_key_derivation_input_bytes(&op, PSA_KEY_DERIVATION_INPUT_PASSWORD, bytes, size) == PSA_SUCCESS &&
        psa_key_derivation_output_bytes(&op, out, 32) == PSA_SUCCESS;
    psa_key_derivation_abort(&op);
    return ok ? KR_OK : KR_ERR_SYSTEM;
}
