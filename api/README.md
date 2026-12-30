# api/ · API de las apps

App de Django sin modelos propios (usa los de `dispositivos` y `relay`). La consumen las apps de Windows y Android.

| Ruta | Para qué |
|---|---|
| `POST /api/v1/enroll` | Alta automática: la app se registra y recibe su ID de 9 cifras. Es idempotente |
| `POST /api/v1/heartbeat` | Señal de presencia cada 30 s, con el inventario del equipo |
| `POST /api/v1/vincular` | Inicia sesión con una cuenta activa en la app (desde la 048 no agrega el equipo) |
| `POST /api/v1/desvincular` | Quita el vínculo y conserva el ID |
| `POST /api/v1/equipos` | Lista los equipos agregados a la cuenta con sesión iniciada |
| `POST /api/v1/equipos/clave` | Consulta, guarda o borra la contraseña remota de la ficha |
| `POST /api/v1/equipos/vincular` | Vincula un equipo a la cuenta o lo desvincula (entrada 044) |
| `POST /api/v1/actualizacion` | Versión disponible de Windows o Android, SHA-256 y tamaño |
| `POST /api/v1/actualizacion/descargar` | Paquete de la arquitectura solicitada |
| `POST /api/v1/sesiones/nota` | Guarda la nota del técnico en una sesión aceptada |
| `GET /salud/` | Estado del servicio |

- `views.py` valida tamaño, JSON, campos, token y límites por IP o equipo.
- `urls.py` define las rutas.
- `tests/` tiene las pruebas.

El contrato completo (cabeceras, campos y respuestas) está en [docs/PANEL.md](../docs/PANEL.md).

## Cuenta del panel

Todas las operaciones POST usan `Authorization: Bearer <token del equipo de 64 dígitos hexadecimales en minúsculas>`. Tanto `enroll` como `heartbeat` devuelven además `cuenta` con el usuario o `""`.

El inventario de ambas rutas admite `bateria` (entero de 0 a 100) y `cargando` (booleano). Omitir un campo conserva su valor. Enviar `null` lo borra. Un valor inválido devuelve 400.

- `POST /api/v1/vincular` recibe JSON `{"usuario":"ana","clave":"clave-de-prueba"}`. Los dos textos son obligatorios y admiten hasta 150 y 128 caracteres respectivamente. Con credenciales válidas responde `200 {"codigo":123456789,"intervalo":30,"cuenta":"ana","nombre":"Ana Pérez"}`. Si la cuenta no tiene nombre completo, `nombre` contiene el usuario. La clave no se guarda ni se registra.
- `POST /api/v1/desvincular` acepta `{}` o cuerpo vacío y responde `200 {"codigo":123456789,"intervalo":30,"cuenta":""}`.
- Errores de estas rutas — `400` por JSON o datos inválidos, `401` si el token es inválido o desconocido, `403` por equipo de baja, `413` si supera 16 KiB y `503` si no hay servicio. Vincular devuelve `403 {"error":"credenciales"}` para usuario o clave incorrectos y cuenta inactiva, y `429` al superar 10 intentos por IP o por equipo en una ventana de 10 minutos.

## Sesión iniciada y equipos agregados (entrada 048)

Cada equipo guarda dos cosas distintas:
- `sesion_cuenta`: el usuario con el que se inició sesión en la app de ese equipo (`/api/v1/vincular`). Autoriza las rutas `equipos*` y es el `cuenta` que devuelven `enroll`, `heartbeat` y `vincular`.
- `cuenta`: a qué usuario se **agregó** el equipo («Mis equipos»). Solo cambia con `/api/v1/equipos/vincular`, que acepta también el ID del propio equipo («Agregar este equipo a mi cuenta»).

Iniciar sesión ya no agrega el equipo. La migración `dispositivos.0011` pasó los vínculos que se habían creado al iniciar sesión a `sesion_cuenta` y dejó los equipos sin agregar: en producción no había ninguna vinculación explícita. La contraseña guardada se puede ver del propio equipo, de los agregados y, para un administrador, de cualquiera.

## Equipos de la cuenta · 042

Las dos rutas requieren un equipo activo vinculado a una cuenta activa. Comparten un límite de 30 pedidos por minuto por equipo. Enviar JSON por HTTPS, máximo 16 KiB. Las respuestas llevan `Cache-Control: no-store`.

- `POST /api/v1/equipos` recibe `{}` y devuelve `200 {"equipos":[...]}` con hasta 500 equipos de esa cuenta, incluido el solicitante. Primero aparecen los que están en línea, luego se ordena por nombre. Cada fila incluye ID, nombre, alias, sistema y versión, cliente, presencia y tiempos en segundos, batería, cargador, indicador de contraseña guardada y versión de Kairos. Ver [campos y ejemplo](../docs/PANEL.md#equipos-de-la-cuenta--042).
- `POST /api/v1/equipos/clave` con `{"codigo":960833734,"accion":"ver"}` requiere `dispositivos.ver_contrasenas` y devuelve `200 {"clave":"..."}` o `{"clave":""}` si está vacía.
- La misma ruta con `{"codigo":960833734,"accion":"guardar","clave":"valor-de-prueba"}` requiere `dispositivos.change_equipo` y devuelve `200 {}`. Acepta hasta 128 caracteres sin NUL. `""` borra la contraseña. Solo cambia la ficha. La API cifra el valor y audita ambas operaciones sin registrar el secreto.
- Errores comunes de estas dos rutas incluyen `400 json_invalido`, `401 token_invalido`, `403 sin_cuenta`, `413 cuerpo_demasiado_grande`, `429 demasiadas_solicitudes` y `503` por servicio o cifrado no disponible. Para la contraseña se devuelve `404 equipo_desconocido` si el destino no existe, está de baja o pertenece a otra cuenta, y `403 sin_permiso` si falta el permiso.

## Versión 2 de la lista y vincular (entrada 044)

- `POST /api/v1/equipos` con `{"version": 2}` responde `{"version": 2, "equipos": [...]}`.
  - Cada equipo trae los 13 campos de siempre más `vinculado` (true si es de esta cuenta) y `cuenta` (usuario de su cuenta, o "").
  - Si el usuario tiene `dispositivos.view_equipo` (personal del panel), la lista incluye **todos** los equipos activos; si no, solo los de su cuenta.
  - Orden: vinculados, en línea y por nombre.
  - Con `{}` responde lo mismo que antes, para la app 0.5.1.
- `POST /api/v1/equipos/vincular` con `{"codigo": N, "vincular": true|false}`:
  - **Permisos:** requiere `dispositivos.change_equipo`, y además `view_equipo` para un equipo que no es de la cuenta.
  - **Desvincular** solo afecta a los equipos propios.
  - **Respuesta:** `200 {"codigo": N, "vinculado": bool}`. Si no hay permiso, `403 sin_permiso`; si el equipo no existe, está dado de baja o es ajeno sin permiso, `404 equipo_desconocido`.
  - **Auditoría:** queda en `dispositivos.auditoria`.
- `POST /api/v1/equipos/clave` también llega a cualquier equipo activo cuando el usuario tiene `view_equipo`.

## Permisos de la lista (entrada 045)

- **Cada usuario ve solo sus equipos.** Con `{"version": 2, "todos": true}` un administrador (superusuario o rol Administrador) ve todos. Si mandó `todos`, la respuesta agrega `"administrador": bool`; sin `todos` no, porque la app 0.5.2 no acepta claves nuevas.
- **Vincular por ID:** requiere `change_equipo`. Un equipo sin cuenta se puede agregar. Uno de otra cuenta, solo un administrador; si no, `409 vinculado_a_otra_cuenta`.
- **Contraseña de un equipo ajeno:** solo un administrador.

## Actualización de la app (entradas 047 y 050)

- `POST /api/v1/actualizacion` con `{"arquitectura": "x86"|"x64"|"android"}` y el token del equipo devuelve `200 {"version", "sha256", "tamano"}`.
  - Toma el `.exe` de Windows o `KairosRemote-android.apk` de Descargas. Para Android se requieren `KairosRemote-android.sha256` y `KairosRemote-android.version` junto al APK principal. Si falta el paquete, el hash no coincide o falta la versión, devuelve `404 sin_paquete`. El complemento `android-control` queda fuera de esta ruta.
  - Límite: 10 solicitudes por hora por equipo entre consulta y descarga, sumando las arquitecturas.
- `POST /api/v1/actualizacion/descargar` recibe el mismo JSON y devuelve el binario con `X-Kairos-Sha256` y `X-Kairos-Version`. No depende de que Descargas esté habilitada para el público.

## Nota de la sesión (051)

`POST /api/v1/sesiones/nota` con el Bearer del equipo técnico recibe `{"sesion":"01020304-0506-0708-090a-0b0c0d0e0f10","nota":"Se revisó la impresora."}`. Solo se admiten esos dos campos. El UUID se escribe con guiones. La nota es texto plano de hasta 2000 caracteres, sin NUL, con al menos un carácter que no sea espacio en blanco. El cuerpo admite 16 KiB.

Devuelve `200 {"codigo":123456789}` con el ID del técnico al guardar o reemplazar la nota. Exige que la sesión se haya aceptado, incluso si el relay todavía está procesando el cierre. Devuelve 404 para sesiones ajenas, inexistentes o sin aceptar, 401 por token inválido, 403 por equipo de baja, 400 por formato o texto inválido, 413 por tamaño del cuerpo y 503 si falla la base. Requiere `relay.0005_sesion_nota`.
