// SOLO PARA PRUEBAS. Certificados y claves autofirmados generados el 2026-12-26 para
// pruebas.kairos.invalid. No protegen nada y nunca deben usarse fuera de las pruebas.
#pragma once
#include <cstdint>

static const char kPrueba_valido_CERT[] =
    "-----BEGIN CERTIFICATE-----\n"
    "MIIBmzCCAUGgAwIBAgIUUPubbU4qnTSDBgEfg0Wz24uLNA4wCgYIKoZIzj0EAwIw\n"
    "ITEfMB0GA1UEAwwWcHJ1ZWJhcy5rYWlyb3MuaW52YWxpZDAgFw0yNjEyMjYyMjU2\n"
    "MDVaGA8yMTI2MTIwMjIyNTYwNVowITEfMB0GA1UEAwwWcHJ1ZWJhcy5rYWlyb3Mu\n"
    "aW52YWxpZDBZMBMGByqGSM49AgEGCCqGSM49AwEHA0IABEODkQxp/z5jBN1L0Yp/\n"
    "thlJwog+54psCgtGvp/sMscFukuuz0qC4t02D/cfW/M1yp444R29CjNUvI3iiRCj\n"
    "SMKjVTBTMB0GA1UdDgQWBBQUwGWTzg+oFdSR/1QyqmXO+S+i6DAPBgNVHRMBAf8E\n"
    "BTADAQH/MCEGA1UdEQQaMBiCFnBydWViYXMua2Fpcm9zLmludmFsaWQwCgYIKoZI\n"
    "zj0EAwIDSAAwRQIhAMA7VT4uy4KDS9QfohBdYrcNPw1T9HwtyAdW85/EHgm/AiBP\n"
    "tEMUNBG0D/namE0gLjpl2RUdF2GCjejvXLYS0prtng==\n"
    "-----END CERTIFICATE-----\n";

static const char kPrueba_valido_KEY[] =
    "-----BEGIN PRIVATE KEY-----\n"
    "MIGHAgEAMBMGByqGSM49AgEGCCqGSM49AwEHBG0wawIBAQQg6IHoWtgk2jtUwfYB\n"
    "h1b/5uW9oGLUTCJNkcykjtCUsDmhRANCAARDg5EMaf8+YwTdS9GKf7YZScKIPueK\n"
    "bAoLRr6f7DLHBbpLrs9KguLdNg/3H1vzNcqeOOEdvQozVLyN4okQo0jC\n"
    "-----END PRIVATE KEY-----\n";

static const uint8_t kPrueba_valido_PIN[32] = {0x1c, 0x5b, 0x28, 0x95, 0xa0, 0xbb, 0x22, 0xcf, 0x9c, 0x58, 0x6d, 0x8b, 0xec, 0x41, 0x9f, 0x5f, 0xf0, 0x00, 0x9e, 0x7d, 0x04, 0xba, 0xab, 0x6c, 0xae, 0x40, 0x65, 0x9d, 0x7c, 0xab, 0xf5, 0x9a};

static const char kPrueba_impostor_CERT[] =
    "-----BEGIN CERTIFICATE-----\n"
    "MIIBmjCCAUGgAwIBAgIUOVb+ph3sm/T6mFjCMCfxPf9SRwwwCgYIKoZIzj0EAwIw\n"
    "ITEfMB0GA1UEAwwWcHJ1ZWJhcy5rYWlyb3MuaW52YWxpZDAgFw0yNjEyMjYyMjU2\n"
    "MDVaGA8yMTI2MTIwMjIyNTYwNVowITEfMB0GA1UEAwwWcHJ1ZWJhcy5rYWlyb3Mu\n"
    "aW52YWxpZDBZMBMGByqGSM49AgEGCCqGSM49AwEHA0IABEcD9K6GxMhF/Vh+r4LR\n"
    "j8+7yQJDjyEc9yqyO6MIx+KQokxv/FhFnr+LSFtZ6QMY01XakoXXk2mhK7nUXUnH\n"
    "pUCjVTBTMB0GA1UdDgQWBBQB1PzDyuVtI8mGMACxmkD08lyOGzAPBgNVHRMBAf8E\n"
    "BTADAQH/MCEGA1UdEQQaMBiCFnBydWViYXMua2Fpcm9zLmludmFsaWQwCgYIKoZI\n"
    "zj0EAwIDRwAwRAIgB9MTy6/fVFQIVlVHolpmJfebokgsPTlb17fw0qywT6kCIA3T\n"
    "iKQ7rzxu++11XmAymUDiCKcc80a3rVNjpVfA6FWO\n"
    "-----END CERTIFICATE-----\n";

static const char kPrueba_impostor_KEY[] =
    "-----BEGIN PRIVATE KEY-----\n"
    "MIGHAgEAMBMGByqGSM49AgEGCCqGSM49AwEHBG0wawIBAQQgE61NATwM/1ECP7cr\n"
    "hCBn6rBYWTOX7K/bb8vSAZKBftShRANCAARHA/SuhsTIRf1Yfq+C0Y/Pu8kCQ48h\n"
    "HPcqsjujCMfikKJMb/xYRZ6/i0hbWekDGNNV2pKF15NpoSu51F1Jx6VA\n"
    "-----END PRIVATE KEY-----\n";

static const uint8_t kPrueba_impostor_PIN[32] = {0x88, 0x43, 0xd0, 0x75, 0xd7, 0xc7, 0x63, 0xb5, 0x67, 0x85, 0xa6, 0xb5, 0x91, 0x5b, 0xd6, 0x3e, 0x56, 0x49, 0xdc, 0xbe, 0x4f, 0xdb, 0x63, 0x56, 0x12, 0x0b, 0xa7, 0xe4, 0xf7, 0x78, 0xe9, 0x48};
