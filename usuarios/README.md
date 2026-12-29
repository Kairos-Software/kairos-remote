# usuarios/ · Usuarios, roles y cuenta propia

App de Django sin modelos propios: usa los usuarios y grupos de Django (`auth`).

| Pantalla | Ruta | Permiso necesario |
|---|---|---|
| Usuarios | `/usuarios/` | Ver usuarios |
| Alta y edición de usuario | `/usuarios/nuevo/`, `/usuarios/<id>/` | Ver usuarios y crear o editar usuarios |
| Roles y permisos | `/roles/` | Ver roles |
| Alta y edición de rol | `/roles/nuevo/`, `/roles/<id>/` | Ver roles y crear o editar roles |
| Personalizar panel | `/roles/personalizar/` | Superusuario o Administrador con acceso a Roles |
| Mi cuenta | `/mi-cuenta/` | Ninguno: cualquier usuario que ingresó |

- `views.py` contiene el catálogo de permisos en español (`PERMISOS`) y las reglas de seguridad: nadie puede desactivarse ni quitarse el acceso a Usuarios, y solo un superusuario ve superusuarios.
- `templates/usuarios/` tiene las pantallas.
- `tests/` tiene las pruebas.

## Secciones del panel · 047

El catálogo de [proyecto/panel.py](../proyecto/panel.py) define los nueve apartados. El middleware comparte la visibilidad y los textos por solicitud. El decorador `section_required` comprueba la misma regla en vistas principales, secundarias y acciones. Los permisos de creación, edición, eliminación y consulta de contraseñas se comprueban aparte.

En el editor de roles, **Mostrar en el panel** habilita una sección si el usuario tiene el permiso requerido. Se suman las secciones de todos sus grupos. El superusuario ve todo. Equipos, Clientes, Sesiones y Descargas aparecen marcadas inicialmente en cualquier rol. Administrador tiene además Gestor de IDs, Versiones, Configuración, Usuarios y Roles y permisos. Una cuenta sin roles conserva Mi cuenta y Cerrar sesión.

- `dispositivos.PanelVisibility` guarda la lista de claves por grupo. Una lista vacía apaga todo. Los grupos sin registro, incluidos los creados al finalizar una instalación nueva, usan los valores iniciales hasta que se editen. La migración `0010_secciones_panel` guarda los valores para los grupos preexistentes.
- `dispositivos.PanelText` guarda el nombre (40 caracteres) y la descripción (240) para todos los roles. **Restablecer** vacía ambos campos de una sección. **Guardar cambios** confirma la edición. Un campo vacío recupera el original. Las plantillas escapan ambos textos.
- Las pruebas de acceso y personalización están en `tests/test_secciones.py`. La actualización desde 0009 se comprueba en `dispositivos/tests/test_migracion_panel.py`. Ver [la tabla de permisos y el uso del panel](../docs/PANEL.md#secciones-y-textos-del-panel--047).
