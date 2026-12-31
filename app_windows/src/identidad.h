// Identidad del equipo: token secreto del dispositivo y último ID recibido del panel.
// Se guarda cifrada con DPAPI (disponible en Vista) en la carpeta de datos.
#pragma once

#include "kairos/kairos.h"

#include <string>

struct Identidad {
    uint8_t token[KR_DEVICE_TOKEN_SIZE] = {};
    uint32_t codigo = 0;  // 0 hasta el primer alta correcta
};

enum class Carga { Ok, NoExiste, Danada, Error };

// %LOCALAPPDATA%\KairosRemote\equipo (vacío si no se pudo obtener).
std::wstring carpeta_datos_predeterminada();

Carga cargar_identidad(const std::wstring& carpeta, Identidad* out);
// Escritura atómica: archivo temporal y reemplazo.
bool guardar_identidad(const std::wstring& carpeta, const Identidad& id);
// Aparta un archivo que no se pudo descifrar (por ejemplo, copiado de otro usuario) sin borrarlo.
void apartar_identidad_danada(const std::wstring& carpeta);
// Genera un token nuevo con el generador criptográfico del motor.
bool nueva_identidad(Identidad* out);
void borrar(Identidad* id);

// Prueba de acceso ligada a la cuenta de Windows y al ID de destino.
bool save_access(const std::wstring& folder, uint32_t code, uint8_t proof[32]);
bool load_access(const std::wstring& folder, uint32_t code, uint8_t proof[32]);
bool remove_access(const std::wstring& folder);

// Una única escritura atómica de la prueba y del cambio pendiente. Sin prueba = baja.
bool save_pending_access(const std::wstring& folder, uint32_t code, const uint8_t* proof, const char* password);
// NoExiste incluye las pruebas de 32 bytes sin cambio pendiente (también las anteriores a 0.8.1).
Carga load_pending_access(const std::wstring& folder, uint32_t code, uint8_t (&proof)[32], char (&password)[129]);
