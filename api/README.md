# api/ · API de las apps

App de Django sin modelos propios (usa los de `dispositivos`). La consumen las apps de Windows y Android.

| Ruta | Para qué |
|---|---|
| `POST /api/v1/enroll` | Alta automática: la app se registra y recibe su ID de 9 cifras. Es idempotente |
| `POST /api/v1/heartbeat` | Señal de presencia cada 30 s, con el inventario del equipo |
| `POST /api/v1/vincular` | Vincula una cuenta activa a la instalación |
| `POST /api/v1/desvincular` | Quita el vínculo y conserva el ID |
| `GET /salud/` | Estado del servicio |

- `views.py` valida todo lo que llega: tamaño, JSON, campos, token y límites por IP.
- `urls.py` define las rutas.
- `tests/` tiene las pruebas.

El contrato completo (cabeceras, campos y respuestas) está en [docs/PANEL.md](../docs/PANEL.md).

## Cuenta del panel

Las cuatro operaciones POST usan `Authorization: Bearer <token del equipo de 64 dígitos hexadecimales en minúsculas>`. Tanto `enroll` como `heartbeat` devuelven además `cuenta` con el usuario o `""`.

- `POST /api/v1/vincular` recibe JSON `{"usuario":"ana","clave":"clave-de-prueba"}`. Los dos textos son obligatorios y admiten hasta 150 y 128 caracteres respectivamente. Con credenciales válidas responde `200 {"codigo":123456789,"intervalo":30,"cuenta":"ana","nombre":"Ana Pérez"}`. Si la cuenta no tiene nombre completo, `nombre` contiene el usuario. La clave no se guarda ni se registra.
- `POST /api/v1/desvincular` acepta `{}` o cuerpo vacío y responde `200 {"codigo":123456789,"intervalo":30,"cuenta":""}`.
- Errores de estas rutas — `400` por JSON o datos inválidos, `401` si el token es inválido o desconocido, `403` por equipo de baja, `413` si supera 16 KiB y `503` si no hay servicio. Vincular devuelve `403 {"error":"credenciales"}` para usuario o clave incorrectos y cuenta inactiva, y `429` al superar 10 intentos por IP o por equipo en una ventana de 10 minutos.
