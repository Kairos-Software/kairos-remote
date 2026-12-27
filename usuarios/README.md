# usuarios/ · Usuarios, roles y cuenta propia

App de Django sin modelos propios: usa los usuarios y grupos de Django (`auth`).

| Pantalla | Ruta | Permiso necesario |
|---|---|---|
| Usuarios | `/usuarios/` | Ver usuarios |
| Alta y edición de usuario | `/usuarios/nuevo/`, `/usuarios/<id>/` | Crear o editar usuarios |
| Roles y permisos | `/roles/` | Ver roles |
| Alta y edición de rol | `/roles/nuevo/`, `/roles/<id>/` | Crear o editar roles |
| Mi cuenta | `/mi-cuenta/` | Ninguno: cualquier usuario que ingresó |

- `views.py` contiene el catálogo de permisos en español (`PERMISOS`) y las reglas de seguridad: nadie puede desactivarse ni quitarse el acceso a Usuarios, y solo un superusuario ve superusuarios.
- `templates/usuarios/` tiene las pantallas.
- `tests/` tiene las pruebas.
