# api/ · API de las apps

App de Django sin modelos propios (usa los de `dispositivos`). La consumen las apps de Windows y Android.

| Ruta | Para qué |
|---|---|
| `POST /api/v1/enroll` | Alta automática: la app se registra y recibe su ID de 9 cifras. Es idempotente |
| `POST /api/v1/heartbeat` | Señal de presencia cada 30 s, con el inventario del equipo |
| `GET /salud/` | Estado del servicio |

- `views.py` valida todo lo que llega: tamaño, JSON, campos, token y límites por IP.
- `urls.py` define las rutas.
- `tests/` tiene las pruebas.

El contrato completo (cabeceras, campos y respuestas) está en [docs/PANEL.md](../docs/PANEL.md).
