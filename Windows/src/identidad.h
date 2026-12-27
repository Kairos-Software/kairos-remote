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
