/* Kairos Remote · núcleo del motor (API C estable).
 * La interfaz WPF la usa por P/Invoke y Android por JNI. Ver Motor/PROTOCOLO.md. */
#ifndef KAIROS_KAIROS_H
#define KAIROS_KAIROS_H

#include <stddef.h>
#include <stdint.h>

#if defined(_WIN32) && defined(KAIROS_BUILDING_DLL)
#define KR_API __declspec(dllexport)
#elif defined(_WIN32) && defined(KAIROS_USING_DLL)
#define KR_API __declspec(dllimport)
#elif defined(__GNUC__)
#define KR_API __attribute__((visibility("default")))
#else
#define KR_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef enum kr_status {
    KR_OK = 0,
    KR_NEED_MORE = 1,        /* faltan bytes para completar la cabecera */
    KR_WANT_IO = 2,          /* el transporte no tiene datos o espacio ahora; reintentar */
    KR_CLOSED = 3,           /* el otro extremo cerró la sesión TLS de forma ordenada */
    KR_ERR_ARGUMENT = -1,
    KR_ERR_MAGIC = -2,
    KR_ERR_VERSION = -3,
    KR_ERR_TYPE = -4,
    KR_ERR_TOO_LARGE = -5,
    KR_ERR_BUFFER = -6,
    KR_ERR_UNSUPPORTED = -7,
    KR_ERR_SYSTEM = -8,
    KR_ERR_TLS = -9,         /* fallo del protocolo TLS o de la configuración criptográfica */
    KR_ERR_PIN = -10,        /* la clave pública del servidor no coincide con la fijada */
    KR_ERR_IO = -11          /* el transporte informó un error */
} kr_status;

/* Versión del núcleo, por ejemplo "0.1.0". Cadena estática. */
KR_API const char* kr_version(void);

/* ---- Tramas del protocolo de aplicación ---------------------------------- */

#define KR_FRAME_HEADER_SIZE 8u
#define KR_PROTOCOL_VERSION 1u
#define KR_MAX_PAYLOAD (4u * 1024u * 1024u)

typedef enum kr_frame_type {
    KR_FRAME_HELLO = 1,
    KR_FRAME_SESSION_REQUEST = 2,
    KR_FRAME_SESSION_ACCEPT = 3,
    KR_FRAME_SESSION_REJECT = 4,
    KR_FRAME_VIDEO = 5,
    KR_FRAME_CLOSE = 6,
    KR_FRAME_TYPE_MAX = KR_FRAME_CLOSE
} kr_frame_type;

typedef struct kr_frame_header {
    uint8_t type;            /* kr_frame_type */
    uint32_t payload_length; /* bytes que siguen a la cabecera */
} kr_frame_header;

/* Escribe la cabecera en out (al menos KR_FRAME_HEADER_SIZE bytes). */
KR_API kr_status kr_frame_encode_header(const kr_frame_header* header, uint8_t* out, size_t out_size);

/* Lee una cabecera. Con menos de KR_FRAME_HEADER_SIZE bytes devuelve KR_NEED_MORE
 * sin tocar *header. Nunca lee fuera de [data, data + size). */
KR_API kr_status kr_frame_decode_header(const uint8_t* data, size_t size, kr_frame_header* header);

/* ---- Captura de pantalla (Windows) ---------------------------------------- */

typedef struct kr_capturer kr_capturer;

typedef struct kr_image {
    const uint8_t* pixels; /* BGRA de 32 bits, de arriba abajo; válido hasta la próxima captura */
    uint32_t width;
    uint32_t height;
    uint32_t stride;       /* bytes por fila */
} kr_image;

/* Abre el monitor principal con GDI (compatible con Windows 7). El proceso que llama
 * debe declararse consciente de DPI para obtener la resolución real. */
KR_API kr_status kr_capturer_open(kr_capturer** out);
KR_API kr_status kr_capturer_frame(kr_capturer* capturer, kr_image* image);
KR_API void kr_capturer_close(kr_capturer* capturer);

/* ---- Mensajes de sesión (Protocol Buffers, nanopb 0.4.9.3) -----------------
 * Esquema en Motor/proto/kairos.proto. Cada encode escribe la carga de una trama;
 * cada decode valida tamaños, rangos y que los identificadores no sean nulos. */

#define KR_SESSION_ID_SIZE 16u
#define KR_DEVICE_TOKEN_SIZE 32u

enum {
    KR_PERM_VIEW = 1,
    KR_PERM_CONTROL = 2,
    KR_PERM_CLIPBOARD = 4,
    KR_PERM_FILES = 8,
    KR_PERM_AUDIO = 16,
    KR_PERM_ALL = 31
};

typedef struct kr_msg_hello {
    uint32_t protocol_version;
    uint8_t device_token[KR_DEVICE_TOKEN_SIZE];
    char client_version[33];          /* terminada en cero */
} kr_msg_hello;

typedef struct kr_msg_session_request {
    uint8_t session_id[KR_SESSION_ID_SIZE];
    uint32_t target_code;             /* 100000000..999999999 */
    uint32_t permissions;             /* KR_PERM_* combinados */
    char technician_name[65];         /* terminada en cero */
} kr_msg_session_request;

typedef struct kr_msg_session_accept {
    uint8_t session_id[KR_SESSION_ID_SIZE];
    uint32_t granted_permissions;
} kr_msg_session_accept;

typedef struct kr_msg_session_reject {
    uint8_t session_id[KR_SESSION_ID_SIZE];
    uint32_t reason;                  /* 0..4, ver kairos.proto */
} kr_msg_session_reject;

typedef struct kr_msg_video {
    uint8_t session_id[KR_SESSION_ID_SIZE];
    uint64_t sequence;
    uint32_t width;
    uint32_t height;
    int keyframe;
    const uint8_t* data;              /* al decodificar apunta dentro del búfer de entrada */
    size_t size;
} kr_msg_video;

typedef struct kr_msg_close {
    uint8_t session_id[KR_SESSION_ID_SIZE];
    uint32_t reason;                  /* 0..3, ver kairos.proto */
} kr_msg_close;

KR_API kr_status kr_msg_encode_hello(const kr_msg_hello* m, uint8_t* out, size_t out_size, size_t* written);
KR_API kr_status kr_msg_decode_hello(const uint8_t* data, size_t size, kr_msg_hello* m);
KR_API kr_status kr_msg_encode_session_request(const kr_msg_session_request* m, uint8_t* out, size_t out_size,
                                               size_t* written);
KR_API kr_status kr_msg_decode_session_request(const uint8_t* data, size_t size, kr_msg_session_request* m);
KR_API kr_status kr_msg_encode_session_accept(const kr_msg_session_accept* m, uint8_t* out, size_t out_size,
                                              size_t* written);
KR_API kr_status kr_msg_decode_session_accept(const uint8_t* data, size_t size, kr_msg_session_accept* m);
KR_API kr_status kr_msg_encode_session_reject(const kr_msg_session_reject* m, uint8_t* out, size_t out_size,
                                              size_t* written);
KR_API kr_status kr_msg_decode_session_reject(const uint8_t* data, size_t size, kr_msg_session_reject* m);
KR_API kr_status kr_msg_encode_video(const kr_msg_video* m, uint8_t* out, size_t out_size, size_t* written);
KR_API kr_status kr_msg_decode_video(const uint8_t* data, size_t size, kr_msg_video* m);
KR_API kr_status kr_msg_encode_close(const kr_msg_close* m, uint8_t* out, size_t out_size, size_t* written);
KR_API kr_status kr_msg_decode_close(const uint8_t* data, size_t size, kr_msg_close* m);

/* ---- Video VP8 (libvpx 1.17.0, modo tiempo real) --------------------------- */

typedef struct kr_encoder kr_encoder;
typedef struct kr_decoder kr_decoder;

typedef struct kr_packet {
    const uint8_t* data;   /* válido hasta la próxima llamada sobre el mismo codificador */
    size_t size;
    int keyframe;          /* 1 si el fotograma se decodifica sin depender de anteriores */
} kr_packet;

/* Codificador para contenido de pantalla. bitrate_kbps es el objetivo medio. */
KR_API kr_status kr_encoder_open(uint32_t width, uint32_t height, uint32_t fps, uint32_t bitrate_kbps,
                                 kr_encoder** out);
/* Convierte la imagen BGRA y la codifica. Con force_keyframe != 0 emite un fotograma
 * independiente (por ejemplo, al unirse un técnico o tras una pérdida). Si el
 * codificador decide descartar el fotograma, packet->size es 0. */
KR_API kr_status kr_encoder_encode(kr_encoder* encoder, const kr_image* image, int force_keyframe,
                                   kr_packet* packet);
KR_API void kr_encoder_close(kr_encoder* encoder);

KR_API kr_status kr_decoder_open(kr_decoder** out);
/* Decodifica un paquete y entrega la imagen BGRA (válida hasta la próxima llamada). */
KR_API kr_status kr_decoder_decode(kr_decoder* decoder, const uint8_t* data, size_t size, kr_image* image);
KR_API void kr_decoder_close(kr_decoder* decoder);

/* ---- TLS 1.3 con clave del servidor fijada (Mbed TLS 4.1 LTS) -------------
 * El núcleo no abre sockets: el llamador aporta el transporte con dos funciones.
 * Devuelven los bytes transferidos (> 0), KR_IO_WOULD_BLOCK si no hay datos o
 * espacio en este momento, o un valor negativo ante error o cierre del transporte. */

#define KR_IO_WOULD_BLOCK 0
#define KR_KEY_PIN_SIZE 32u

typedef int (*kr_send_fn)(void* user, const uint8_t* data, size_t len);
typedef int (*kr_recv_fn)(void* user, uint8_t* data, size_t len);

typedef struct kr_tls kr_tls;

/* Cliente TLS 1.3. Solo acepta el servidor cuya clave pública (SubjectPublicKeyInfo
 * DER) tenga el SHA-256 indicado; no consulta autoridades certificadoras. */
KR_API kr_status kr_tls_client_new(const char* server_name, const uint8_t server_key_sha256[KR_KEY_PIN_SIZE],
                                   kr_send_fn send, kr_recv_fn recv, void* user, kr_tls** out);
/* Avanza el handshake: KR_OK al terminar, KR_WANT_IO para reintentar, o error. */
KR_API kr_status kr_tls_handshake(kr_tls* tls);
KR_API kr_status kr_tls_write(kr_tls* tls, const uint8_t* data, size_t len, size_t* written);
/* KR_CLOSED cuando el servidor cerró de forma ordenada. */
KR_API kr_status kr_tls_read(kr_tls* tls, uint8_t* data, size_t len, size_t* received);
/* Envía el aviso de cierre si la sesión estaba establecida y libera todo. */
KR_API void kr_tls_free(kr_tls* tls);

#ifdef __cplusplus
}
#endif

#endif
