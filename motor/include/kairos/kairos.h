/* Kairos Remote · núcleo del motor (API C estable).
 * La app Win32 (app_windows/) la enlaza directamente y Android la usará por JNI. Ver motor/PROTOCOLO.md. */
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
    KR_ERR_IO = -11,         /* el transporte informó un error */
    KR_ERR_CERT = -12,       /* cadena de certificados, vigencia o nombre del servidor no válidos */
    KR_ERR_FORMAT = -13      /* respuesta del servidor mal formada o fuera de los límites */
} kr_status;

/* Versión del núcleo, por ejemplo "0.1.0". Cadena estática. */
KR_API const char* kr_version(void);

/* Bytes aleatorios criptográficos (PSA; en Windows usa BCryptGenRandom, apto para Vista). */
KR_API kr_status kr_random_bytes(uint8_t* out, size_t len);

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
    KR_FRAME_WELCOME = 7,    /* el servicio aceptó el HELLO */
    KR_FRAME_PING = 8,       /* señal de vida, sin carga, en ambos sentidos */
    KR_FRAME_INPUT = 9,
    KR_FRAME_CLIPBOARD = 10,
    KR_FRAME_VIDEO_ACK = 11, /* entrada 041: solo con KR_FEATURE_FLOW negociado */
    KR_FRAME_CURSOR = 12,    /* entrada 041: solo con KR_FEATURE_FLOW negociado */
    KR_FRAME_CHAT = 13,
    KR_FRAME_FILE = 14,
    KR_FRAME_MONITORS = 15,
    KR_FRAME_PRIVACY = 16,
    KR_FRAME_SYSTEM = 17,
    KR_FRAME_SETTINGS = 18,
    KR_FRAME_PRECHAT = 19,
    KR_FRAME_TYPE_MAX = KR_FRAME_PRECHAT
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

/* Abre el monitor principal con duplicación DXGI o GDI (desde Vista). El proceso que llama
 * debe declararse consciente de DPI para obtener la resolución real. */
KR_API kr_status kr_capturer_open(kr_capturer** out);
KR_API kr_status kr_capturer_frame(kr_capturer* capturer, kr_image* image);
KR_API void kr_capturer_close(kr_capturer* capturer);

/* Entrada 041. draw = 0: las capturas siguientes no dibujan el puntero en la imagen (viaja
 * aparte en CURSOR). Por omisión se dibuja. */
KR_API kr_status kr_capturer_draw_cursor(kr_capturer* capturer, int draw);

typedef struct kr_cursor_state {
    uint32_t shape;        /* KR_CURSOR_* (forma estándar de Windows; otra: KR_CURSOR_ARROW) */
    int32_t x, y;          /* píxeles del punto activo sobre la imagen capturada */
    int visible;           /* 0 si está oculto o fuera de la imagen */
} kr_cursor_state;

/* Estado actual del puntero del monitor capturado. */
KR_API kr_status kr_capturer_cursor(kr_capturer* capturer, kr_cursor_state* state);

/* ---- Mensajes de sesión (Protocol Buffers, nanopb 0.4.9.3) -----------------
 * Esquema en motor/proto/kairos.proto. Cada encode escribe la carga de una trama;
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

enum { KR_CAP_MULTI_SESSION = 1, KR_CAP_PRECHAT = 2 };

typedef struct kr_msg_hello {
    uint32_t protocol_version;
    uint8_t device_token[KR_DEVICE_TOKEN_SIZE];
    char client_version[33];          /* terminada en cero */
    uint32_t capabilities;
} kr_msg_hello;

enum {
    KR_REJECT_UNSPECIFIED = 0,
    KR_REJECT_DECLINED = 1,
    KR_REJECT_TIMEOUT = 2,
    KR_REJECT_BUSY = 3,
    KR_REJECT_BLOCKED = 4,
    KR_REJECT_OFFLINE = 5,
    KR_REJECT_WRONG_PASSWORD = 6
};

enum {
    KR_CLOSE_UNSPECIFIED = 0,
    KR_CLOSE_USER = 1,
    KR_CLOSE_PERMISSION_REVOKED = 2,
    KR_CLOSE_ERROR = 3
};

typedef struct kr_msg_welcome {
    uint32_t code;                    /* 100000000..999999999 */
    uint32_t ping_interval;           /* segundos, 5..300 */
} kr_msg_welcome;

typedef struct kr_msg_session_request {
    uint8_t session_id[KR_SESSION_ID_SIZE];
    uint32_t target_code;             /* 100000000..999999999 */
    uint32_t permissions;             /* KR_PERM_* combinados */
    char technician_name[65];         /* terminada en cero */
    uint8_t access_proof[32];
    uint32_t access_proof_size;       /* 0 o 32 */
    uint32_t features;                /* KR_FEATURE_* que entiende el técnico (bits desconocidos: 0) */
    char chat_name[129];              /* 055: nombre para el chat (opcional), terminado en cero */
    uint32_t verified;                /* 055: 1 si el relay verificó al técnico (solo lo pone el relay) */
} kr_msg_session_request;

/* Funciones negociadas por sesión (entrada 041). */
#define KR_FEATURE_FLOW 1u
#define KR_FEATURE_FILES 2u
#define KR_FEATURE_CHAT 4u
#define KR_FEATURE_MONITORS 8u
#define KR_FEATURE_PRIVACY 16u
#define KR_FEATURE_SYSTEM 32u
#define KR_FEATURE_FILEMANAGER 64u
#define KR_FEATURE_SETTINGS 128u
#define KR_FEATURE_CLIPFILES 256u
#define KR_FEATURES_KNOWN (KR_FEATURE_FLOW | KR_FEATURE_FILES | KR_FEATURE_CHAT | KR_FEATURE_MONITORS | KR_FEATURE_PRIVACY | KR_FEATURE_SYSTEM | KR_FEATURE_FILEMANAGER | KR_FEATURE_SETTINGS | KR_FEATURE_CLIPFILES)

#define KR_MAX_MONITORS 16u
#define KR_MAX_DESKTOP_PAYLOAD 192u
enum {
    KR_MONITOR_LIST = 1, KR_MONITOR_SELECT,
    KR_PRIVACY_ENABLE, KR_PRIVACY_DISABLE, KR_PRIVACY_KEEPALIVE,
    KR_PRIVACY_OFF, KR_PRIVACY_ON, KR_PRIVACY_UNAVAILABLE, KR_PRIVACY_DENIED,
    KR_SYSTEM_LOCK, KR_SYSTEM_LOGOFF, KR_SYSTEM_LOCKED, KR_SYSTEM_LOGGING_OFF, KR_SYSTEM_FAILED
};
typedef struct kr_rect { int32_t left, top, right, bottom; } kr_rect;
typedef struct kr_msg_desktop {
    uint8_t session_id[KR_SESSION_ID_SIZE];
    uint32_t op, selected, revision, count;
    kr_rect monitors[KR_MAX_MONITORS]; /* índice 1 = monitors[0], siempre la principal */
} kr_msg_desktop;
KR_API kr_status kr_msg_encode_desktop(uint8_t type, const kr_msg_desktop* m, uint8_t* out, size_t capacity, size_t* written);
KR_API kr_status kr_msg_decode_desktop(uint8_t type, const uint8_t* data, size_t size, kr_msg_desktop* m);
KR_API kr_status kr_capturer_open_rect(const kr_rect* area, kr_capturer** out);

KR_API kr_status kr_access_proof(const char* password_utf8, size_t size, uint32_t target_code, uint8_t out[32]);

#define KR_MAX_INPUT_PAYLOAD 4096u
#define KR_MAX_CLIPBOARD_PAYLOAD 262200u
#define KR_MAX_CLIPBOARD_TEXT 262144u

enum {
    KR_INPUT_MOUSE_MOVE = 1, KR_INPUT_MOUSE_DOWN = 2, KR_INPUT_MOUSE_UP = 3,
    KR_INPUT_WHEEL = 4, KR_INPUT_KEY_DOWN = 5, KR_INPUT_KEY_UP = 6, KR_INPUT_TEXT = 7
};

typedef struct kr_msg_input {
    uint8_t session_id[KR_SESSION_ID_SIZE];
    uint32_t kind, x, y, button;
    int32_t wheel;
    uint32_t key;
    char text[65];                    /* UTF-8 terminado en cero */
} kr_msg_input;

typedef struct kr_msg_clipboard {
    uint8_t session_id[KR_SESSION_ID_SIZE];
    const uint8_t* text;              /* apunta al búfer original, puede ser NULL si size == 0 */
    size_t size;
} kr_msg_clipboard;

/* Entrada 051. Al decodificar, text y data apuntan a la carga del llamador. */
#define KR_MAX_SETTINGS_PAYLOAD 1024u
#define KR_MAX_PRECHAT_PAYLOAD 8192u
enum { KR_SETTINGS_GET = 1, KR_SETTINGS_APPLY, KR_SETTINGS_CHECK, KR_SETTINGS_VALUES,
       KR_SETTINGS_RESULT, KR_SETTINGS_CHECKED,
       KR_SETTINGS_ACCESS };  /* 055, decisión del propietario: fijar (detail) o quitar (vacío) la contraseña de acceso */
/* Operaciones que envía el técnico; el resto las responde el equipo asistido. */
#define KR_SETTINGS_FROM_TECHNICIAN(op) ((op) <= KR_SETTINGS_CHECK || (op) == KR_SETTINGS_ACCESS)
enum { KR_PRE_OPEN = 1, KR_PRE_MESSAGE, KR_PRE_READ, KR_PRE_CLOSE, KR_PRE_UNAVAILABLE, KR_PRE_LIMIT,
       KR_PRE_DELIVERED };  /* 056: el relay entregó la apertura (con el estado del acceso con contraseña) */
typedef struct kr_msg_settings {
    uint8_t session_id[16];
    uint32_t op;
    uint8_t pairs[34];  /* pares de clave e índice, sin repetir */
    size_t size;
    char name[257], detail[257];
} kr_msg_settings;
typedef struct kr_msg_prechat {
    uint8_t id[16];
    uint32_t op, peer;
    char text[8001], name[129];
    uint32_t verified;  /* 055: 1 si el relay verificó al emisor */
    uint32_t access;    /* 056: en DELIVERED, 0 desconocido, 1 sin contraseña, 2 con contraseña de acceso */
} kr_msg_prechat;
KR_API kr_status kr_msg_encode_settings(const kr_msg_settings*, uint8_t*, size_t, size_t*);
KR_API kr_status kr_msg_decode_settings(const uint8_t*, size_t, kr_msg_settings*);
KR_API kr_status kr_msg_encode_prechat(const kr_msg_prechat*, uint8_t*, size_t, size_t*);
KR_API kr_status kr_msg_decode_prechat(const uint8_t*, size_t, kr_msg_prechat*);

#define KR_MAX_CHAT_PAYLOAD 8064u
#define KR_FILE_BLOCK 32768u
#define KR_MAX_FILE_PAYLOAD (KR_FILE_BLOCK + 64u)
#define KR_FILE_LIMIT 2147483648u
typedef kr_msg_clipboard kr_msg_chat;
enum { KR_FILE_DIR = 1, KR_FILE_BEGIN, KR_FILE_DATA, KR_FILE_END, KR_FILE_ACK, KR_FILE_DONE, KR_FILE_CANCEL,
       KR_FILE_LIST, KR_FILE_PAGE, KR_FILE_NEXT, KR_FILE_GET, KR_FILE_MKDIR, KR_FILE_RENAME,
       KR_FILE_TRASH, KR_FILE_RESULT, KR_FILE_CONFLICT, KR_FILE_CHOICE, KR_FILE_RELEASE = 20,
       KR_FILE_CLIPDIR, KR_FILE_CLIPPATH, KR_FILE_CLIPSET, KR_FILE_CLIPOFFER };
enum { KR_FILE_REPLACE = 1, KR_FILE_SKIP, KR_FILE_KEEP };
#define KR_FILE_ROWS 20000u
typedef struct kr_msg_file {
    uint8_t session_id[KR_SESSION_ID_SIZE];
    uint32_t id, op, offset, parent;
    const uint8_t* data;
    size_t size;
    const uint8_t* path;
    size_t path_size;
    uint32_t job;
} kr_msg_file;
KR_API kr_status kr_msg_encode_chat(const kr_msg_chat* m, uint8_t* out, size_t out_size, size_t* written);
KR_API kr_status kr_msg_decode_chat(const uint8_t* data, size_t size, kr_msg_chat* m);
KR_API kr_status kr_msg_encode_file(const kr_msg_file* m, uint8_t* out, size_t out_size, size_t* written);
KR_API kr_status kr_msg_decode_file(const uint8_t* data, size_t size, kr_msg_file* m);
KR_API kr_status kr_panel_build_note_request(const char* host, const uint8_t* token, const uint8_t* session,
                                             const char* note, char* out, size_t out_size, size_t* written);

KR_API kr_status kr_msg_encode_input(const kr_msg_input* m, uint8_t* out, size_t out_size, size_t* written);
KR_API kr_status kr_msg_decode_input(const uint8_t* data, size_t size, kr_msg_input* m);
KR_API kr_status kr_msg_encode_clipboard(const kr_msg_clipboard* m, uint8_t* out, size_t out_size, size_t* written);
KR_API kr_status kr_msg_decode_clipboard(const uint8_t* data, size_t size, kr_msg_clipboard* m);

#define KR_PLATFORM_UNSPECIFIED 0u
#define KR_PLATFORM_WINDOWS 1u
#define KR_PLATFORM_ANDROID 2u

typedef struct kr_msg_session_accept {
    uint8_t session_id[KR_SESSION_ID_SIZE];
    uint32_t granted_permissions;
    uint32_t platform;                /* KR_PLATFORM_* del equipo asistido, 0 si se desconoce */
    uint32_t features;                /* KR_FEATURE_* aceptadas (bits desconocidos: 0) */
    char receiver_name[129];          /* solo lo completa el relay */
} kr_msg_session_accept;

/* VIDEO_ACK: último VIDEO decodificado y mostrado por el técnico (acumulativo). */
typedef struct kr_msg_video_ack {
    uint8_t session_id[KR_SESSION_ID_SIZE];
    uint64_t sequence;
} kr_msg_video_ack;

/* Formas del puntero (CURSOR.shape). */
enum {
    KR_CURSOR_ARROW = 0, KR_CURSOR_IBEAM = 1, KR_CURSOR_HAND = 2, KR_CURSOR_WAIT = 3,
    KR_CURSOR_APPSTARTING = 4, KR_CURSOR_CROSS = 5, KR_CURSOR_SIZENS = 6, KR_CURSOR_SIZEWE = 7,
    KR_CURSOR_SIZENWSE = 8, KR_CURSOR_SIZENESW = 9, KR_CURSOR_SIZEALL = 10, KR_CURSOR_NO = 11,
    KR_CURSOR_HELP = 12, KR_CURSOR_UPARROW = 13, KR_CURSOR_SHAPE_MAX = 15
};

/* CURSOR: forma y posición (0..65535 sobre la imagen) del puntero del receptor. */
typedef struct kr_msg_cursor {
    uint8_t session_id[KR_SESSION_ID_SIZE];
    uint32_t shape;                   /* KR_CURSOR_*, 0..15 */
    uint32_t x, y;                    /* 0..65535 */
    int visible;                      /* 0 o 1 */
} kr_msg_cursor;

KR_API kr_status kr_msg_encode_video_ack(const kr_msg_video_ack* m, uint8_t* out, size_t out_size, size_t* written);
KR_API kr_status kr_msg_decode_video_ack(const uint8_t* data, size_t size, kr_msg_video_ack* m);
KR_API kr_status kr_msg_encode_cursor(const kr_msg_cursor* m, uint8_t* out, size_t out_size, size_t* written);
KR_API kr_status kr_msg_decode_cursor(const uint8_t* data, size_t size, kr_msg_cursor* m);

typedef struct kr_msg_session_reject {
    uint8_t session_id[KR_SESSION_ID_SIZE];
    uint32_t reason;                  /* KR_REJECT_*, ver kairos.proto */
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
    uint32_t reason;                  /* KR_CLOSE_*, ver kairos.proto */
} kr_msg_close;

KR_API kr_status kr_msg_encode_hello(const kr_msg_hello* m, uint8_t* out, size_t out_size, size_t* written);
KR_API kr_status kr_msg_decode_hello(const uint8_t* data, size_t size, kr_msg_hello* m);
KR_API kr_status kr_msg_encode_welcome(const kr_msg_welcome* m, uint8_t* out, size_t out_size, size_t* written);
KR_API kr_status kr_msg_decode_welcome(const uint8_t* data, size_t size, kr_msg_welcome* m);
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
/* Entrada 041: cambia la tasa objetivo sin reiniciar el codificador (sin fotograma clave). */
KR_API kr_status kr_encoder_set_bitrate(kr_encoder* encoder, uint32_t bitrate_kbps);
/* Entrada 048: cuantizador máximo (4..63) de los cuadros que siguen; 0 vuelve al normal. Sirve para que el
 * refinamiento de una pantalla quieta deje el texto nítido aunque la tasa sea baja. */
KR_API kr_status kr_encoder_set_quality(kr_encoder* encoder, uint32_t max_quantizer);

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
/* Cliente TLS 1.3 que valida la cadena del servidor contra las autoridades raíz dadas
 * (PEM terminado en cero, uno o varios certificados), su vigencia y que server_name
 * figure en el certificado. No usa el almacén de Windows. Fallas de cadena, vigencia
 * o nombre devuelven KR_ERR_CERT desde kr_tls_handshake. Lo usa el panel web. */
KR_API kr_status kr_tls_client_new_ca(const char* server_name, const char* ca_pem, kr_send_fn send,
                                      kr_recv_fn recv, void* user, kr_tls** out);
/* Avanza el handshake: KR_OK al terminar, KR_WANT_IO para reintentar, o error. */
KR_API kr_status kr_tls_handshake(kr_tls* tls);
KR_API kr_status kr_tls_write(kr_tls* tls, const uint8_t* data, size_t len, size_t* written);
/* KR_CLOSED cuando el servidor cerró de forma ordenada. */
KR_API kr_status kr_tls_read(kr_tls* tls, uint8_t* data, size_t len, size_t* received);
/* Envía el aviso de cierre si la sesión estaba establecida y libera todo. */
KR_API void kr_tls_free(kr_tls* tls);

/* ---- Panel web: alta automática y señal de presencia ------------------------
 * Contrato en docs/PANEL.md. El núcleo arma la petición HTTP completa y lee la
 * respuesta; el transporte (socket y TLS) lo pone la aplicación. */

typedef enum kr_panel_op {
    KR_PANEL_ENROLL = 1,     /* POST /api/v1/enroll */
    KR_PANEL_HEARTBEAT = 2   /* POST /api/v1/heartbeat */
} kr_panel_op;

/* Inventario del equipo, en UTF-8. Todo es opcional (NULL o ""). Los textos libres se
 * recortan a los límites del panel (128 caracteres; 32 para kairos_version). Se rechazan
 * UTF-8 inválido, caracteres de control y valores fuera de las listas permitidas. */
typedef struct kr_inventory {
    const char* device_name;     /* nombre del equipo */
    const char* os_name;         /* "windows" o "android" */
    const char* os_version;      /* por ejemplo "Windows 10.0.19044" */
    const char* arch;            /* "x86", "x64", "arm", "arm64" o "x86_64" */
    const char* kairos_version;  /* versión de la app */
    int has_battery;             /* 0: ambos valores se envían como null en la señal */
    int battery;                 /* porcentaje 0..100 */
    int charging;                /* 0 o 1 */
} kr_inventory;

#define KR_PANEL_MAX_REQUEST 16384u   /* el panel acepta cuerpos de hasta 16 KiB */
#define KR_PANEL_MAX_RESPONSE 65536u
#define KR_PANEL_MIN_INTERVAL 10u
#define KR_PANEL_MAX_INTERVAL 3600u

/* Arma la petición HTTP/1.0 (sin keep-alive ni respuestas fragmentadas) en out, sin cero
 * final. host es el valor de la cabecera Host: nombre o IP y, si no es el puerto por
 * defecto, ":puerto". enroll_key (X-Kairos-Alta) es opcional y solo se envía en el alta. */
KR_API kr_status kr_panel_build_request(kr_panel_op op, const char* host,
                                        const uint8_t device_token[KR_DEVICE_TOKEN_SIZE],
                                        const char* enroll_key, const kr_inventory* inventory, char* out,
                                        size_t out_size, size_t* written);
KR_API kr_status kr_panel_build_inventory_request(kr_panel_op op, const char* host,
                                        const uint8_t device_token[KR_DEVICE_TOKEN_SIZE],
                                        const char* enroll_key, const kr_inventory* inventory, const char* cpu, const char* ram, char* out,
                                        size_t out_size, size_t* written);

/* ---- Hardware detallado (entrada 032) ----------------------------------------
 * Lo que ve el administrador en el Gestor de IDs: marca y modelo del equipo, discos con sus
 * particiones y espacio, y usuarios del sistema. Todo es opcional; los textos se validan y
 * recortan como los del inventario y las listas tienen un máximo. */

#define KR_PANEL_MAX_DISKS 16u
#define KR_PANEL_MAX_PARTITIONS 32u   /* por disco */
#define KR_PANEL_MAX_USERS 32u

typedef struct kr_partition {
    const char* mount;          /* "C:" o "/data" (16) */
    const char* label;          /* etiqueta del volumen (64) */
    const char* filesystem;     /* "NTFS", "FAT32", "ext4"... (16) */
    uint64_t total_bytes;
    uint64_t free_bytes;        /* no puede superar total_bytes */
} kr_partition;

typedef struct kr_disk {
    const char* model;          /* marca y modelo del disco (128) */
    const char* bus;            /* "SATA", "NVMe", "USB"... (16) */
    uint64_t size_bytes;        /* 0 si no se pudo leer */
    const kr_partition* partitions;
    uint32_t partition_count;
} kr_disk;

typedef struct kr_hardware {
    const char* manufacturer;   /* fabricante del equipo (64) */
    const char* model;          /* modelo del equipo (128) */
    const char* cpu;            /* procesador (128) */
    const char* ram;            /* memoria (32) */
    const kr_disk* disks;
    uint32_t disk_count;
    const char* const* users;   /* usuarios del sistema (64 cada uno) */
    uint32_t user_count;
    const char* current_user;   /* usuario que ejecuta la app (64) */
    /* Entrada 054 (pueden ser NULL o vacíos: no se envían). */
    const char* serial_number;  /* número de serie del equipo (128) */
    const char* part_number;    /* número de parte o SKU (128) */
    const char* office;         /* versiones de Microsoft Office (255) */
    uint32_t autostart;         /* inicia con el sistema: 0 no se informa, 1 no, 2 sí */
    uint32_t access_configured; /* 056: contraseña de acceso configurada: 0 no se informa, 1 no, 2 sí */
} kr_hardware;

/* Como kr_panel_build_inventory_request, con el hardware detallado. hardware puede ser NULL.
 * KR_ERR_ARGUMENT si una lista supera su máximo o un texto es inválido; KR_ERR_BUFFER si la
 * petición no entra en out o supera KR_PANEL_MAX_REQUEST. */
KR_API kr_status kr_panel_build_hardware_request(kr_panel_op op, const char* host,
                                                 const uint8_t device_token[KR_DEVICE_TOKEN_SIZE],
                                                 const char* enroll_key, const kr_inventory* inventory,
                                                 const kr_hardware* hardware, char* out, size_t out_size,
                                                 size_t* written);

/* Ambos textos nulos desvinculan. Para vincular se exigen los dos en UTF-8.
 * El llamador debe borrar la petición después del intercambio. */
KR_API kr_status kr_panel_build_account_request(const char* host, const uint8_t device_token[KR_DEVICE_TOKEN_SIZE],
                                                const char* username, const char* password,
                                                char* out, size_t out_size, size_t* written);

/* Contraseña de este equipo, hasta 128 bytes UTF-8 sin controles. Vacía = borrar.
 * El llamador debe borrar la petición después del intercambio. */
KR_API kr_status kr_panel_build_access_password_request(const char* host,
    const uint8_t device_token[KR_DEVICE_TOKEN_SIZE], const char* password_utf8,
    char* out, size_t out_size, size_t* written);

#define KR_PANEL_MAX_DEVICES 500u
#define KR_PANEL_MAX_DEVICE_RESPONSE (2u * 1024u * 1024u)
typedef enum kr_device_op {
    KR_DEVICE_LIST = 1, KR_DEVICE_VIEW = 2, KR_DEVICE_SAVE = 3,
    KR_DEVICE_LINK = 4, KR_DEVICE_UNLINK = 5,  /* entrada 044: vincular a la cuenta o desvincular */
    KR_DEVICE_LIST_ALL = 6                     /* entrada 045: todos los equipos (solo administradores) */
} kr_device_op;

typedef struct kr_panel_device {
    uint32_t code;
    char name[151], alias[151], client[151], system[151], system_version[151], kairos_version[151];
    int online, has_password;
    int64_t online_seconds, last_seen_seconds; /* -1 si el panel informa null */
    int battery, charging;                    /* -1 si el panel informa null */
    int linked;                               /* entrada 044: 1 si es de esta cuenta, -1 si no se informó */
    char account[151];                        /* entrada 044: usuario de su cuenta, "" si ninguna */
} kr_panel_device;

typedef struct kr_device_reply {
    int http_status;
    size_t count;
    char password[129], error[151];
    int linked;          /* LINK y UNLINK: estado final informado por el panel */
    int admin;           /* LIST y LIST_ALL: 1 si la cuenta es administradora, 0 si no, -1 si no se informó */
} kr_device_reply;

/* LIST usa código 0 y pide la versión 2 (todos los equipos para el personal del panel, con
 * «vinculado» y «cuenta»). Solo SAVE recibe contraseña (vacía para borrar).
 * El llamador borra la petición, la respuesta HTTP y la contraseña después de usarlas. */
KR_API kr_status kr_panel_build_device_request(kr_device_op op, const char* host,
    const uint8_t token[KR_DEVICE_TOKEN_SIZE], uint32_t code, const char* password,
    char* out, size_t out_size, size_t* written);
/* Para LIST, pasar espacio para KR_PANEL_MAX_DEVICES equipos, válido solo con KR_OK y HTTP 200.
 * En las otras operaciones devices puede ser NULL. */
KR_API kr_status kr_panel_parse_device_response(kr_device_op op, const uint8_t* data, size_t size,
    int peer_closed, kr_panel_device* devices, size_t capacity, kr_device_reply* reply);

/* ---- Actualización de la app (entrada 047) ---------------------------------
 * POST /api/v1/actualizacion y /api/v1/actualizacion/descargar con {"arquitectura":"x86"|"x64"}. */
#define KR_PANEL_MAX_UPDATE (12u * 1024u * 1024u)
typedef struct kr_update_info {
    int http_status;
    char version[33];     /* "0.5.4"; solo cifras y puntos */
    char sha256[65];      /* 64 hexadecimales en minúscula */
    uint32_t size;        /* bytes, hasta KR_PANEL_MAX_UPDATE */
    char error[151];      /* si http_status no es 200 */
} kr_update_info;

KR_API kr_status kr_panel_build_update_request(int download, const char* host,
    const uint8_t token[KR_DEVICE_TOKEN_SIZE], const char* arch, char* out, size_t out_size, size_t* written);
KR_API kr_status kr_panel_parse_update_info(const uint8_t* data, size_t size, int peer_closed, kr_update_info* info);
/* Ubica el .exe dentro de la respuesta de la descarga. KR_NEED_MORE mientras falten bytes. */
KR_API kr_status kr_panel_parse_update_file(const uint8_t* data, size_t size, int peer_closed, int* http_status,
                                            size_t* offset, size_t* length);

typedef struct kr_panel_reply {
    char account[601];   /* hasta 150 caracteres UTF-8 */
    char name[1205];     /* nombre y apellido del panel */
    int http_status;     /* 200, 201, 403, ... */
    uint32_t code;       /* ID de 9 cifras; 0 si la respuesta no es 2xx */
    uint32_t interval;   /* segundos entre señales, acotado a [MIN, MAX]; 30 si no vino */
    int is_new;          /* 1 si el alta creó el equipo ahora */
} kr_panel_reply;

/* Lee la respuesta acumulada hasta ahora. KR_NEED_MORE si todavía faltan bytes (si
 * peer_closed != 0 eso pasa a ser KR_ERR_FORMAT). En una respuesta 2xx exige un JSON
 * con "codigo" entre 100000000 y 999999999. Nunca lee fuera de [data, data + size). */
KR_API kr_status kr_panel_parse_response(const uint8_t* data, size_t size, int peer_closed,
                                         kr_panel_reply* reply);

#ifdef __cplusplus
}
#endif

#endif
