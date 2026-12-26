/* Fuente de entropía de Mbed TLS / TF-PSA-Crypto para Windows Vista en adelante.
 *
 * La fuente incluida en TF-PSA-Crypto llama a BCryptGenRandom(NULL, ...,
 * BCRYPT_USE_SYSTEM_PREFERRED_RNG), bandera que no existe en Windows Vista: allí el TLS no
 * podría generar números aleatorios. Esta versión abre explícitamente el generador del
 * sistema (BCRYPT_RNG_ALGORITHM), que funciona desde Vista. Se activa con
 * MBEDTLS_PSA_DRIVER_GET_ENTROPY (ver CMakeLists.txt y DECISION-TECNOLOGIA.md, entrada 020). */
#include <windows.h>
#include <bcrypt.h>
#include <limits.h>

#include <mbedtls/platform.h>
#include <psa/crypto.h>

#ifndef BCRYPT_SUCCESS
#define BCRYPT_SUCCESS(status) (((NTSTATUS)(status)) >= 0)
#endif

int mbedtls_platform_get_entropy(psa_driver_get_entropy_flags_t flags, size_t *estimate_bits,
                                 unsigned char *output, size_t output_size)
{
    BCRYPT_ALG_HANDLE alg = NULL;
    NTSTATUS status;

    if (flags != 0) {
        return PSA_ERROR_NOT_SUPPORTED;
    }
    if (estimate_bits == NULL || (output == NULL && output_size != 0) || output_size > ULONG_MAX) {
        return PSA_ERROR_INSUFFICIENT_ENTROPY;
    }
    status = BCryptOpenAlgorithmProvider(&alg, BCRYPT_RNG_ALGORITHM, NULL, 0);
    if (!BCRYPT_SUCCESS(status)) {
        return PSA_ERROR_INSUFFICIENT_ENTROPY;
    }
    status = BCryptGenRandom(alg, output, (ULONG) output_size, 0);
    BCryptCloseAlgorithmProvider(alg, 0);
    if (!BCRYPT_SUCCESS(status)) {
        return PSA_ERROR_INSUFFICIENT_ENTROPY;
    }
    *estimate_bits = 8 * output_size;
    return 0;
}
