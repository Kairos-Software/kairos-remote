# proyecto/ · Configuración de Django

Configuración general del panel web. No tiene pantallas propias.

| Archivo | Qué hace |
|---|---|
| `settings.py` | Configuración: base de datos, apps instaladas, seguridad, idioma y parámetros de Kairos (`KAIROS`). En producción exige HTTPS y las variables obligatorias |
| `entorno.py` | Lee `.env` y `.env.<entorno>` desde la raíz, sin bibliotecas externas y sin pisar variables del sistema |
| `urls.py` | Rutas principales: ingreso, salida, `/salud/`, `/api/v1/` y las pantallas de `dispositivos` y `usuarios` |
| `wsgi.py` | Punto de entrada para Gunicorn en el servidor |
| `tests.py` | Pruebas de la carga de `.env` |

El administrador de Django (`/admin/`) no se publica: todo se gestiona con pantallas propias.
