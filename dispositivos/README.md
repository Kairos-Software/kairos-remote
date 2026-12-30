# dispositivos/ · Equipos, clientes, versiones y configuración

App de Django con los datos centrales del panel.

| Archivo | Qué hace |
|---|---|
| `models.py` | `Equipo` (cada instalación, con su ID de 9 cifras inmutable hasta la eliminación definitiva), `Cliente`, `ServerConfig`, `ReleaseDraft` y `LimiteSolicitudes` |
| `alcance.py` | Entrada 051: qué ve cada usuario. Un administrador (superusuario o rol Administrador) ve todo; los demás, solo los equipos agregados a su cuenta, los clientes que crearon (`Cliente.propietario`) y las sesiones de sus equipos. Lo ajeno responde 404 |
| `servicios.py` | Lógica del alta automática y de la señal: ID atómico, reintento ante colisiones y límites por IP |
| `vistas.py` | Tablero de Equipos (indicadores, gráficos, búsqueda y filtros), ficha, acciones por lote y consulta auditada de contraseñas |
| `management_views.py` | Clientes, Versiones (borradores privados), Descargas y Configuración |
| `forms.py` | Formularios de filtros, ficha y clientes |
| `secretos.py` | Fernet y comprobación de la clave de despliegue |
| `apps.py` | Roles iniciales (Técnico, Supervisor y Administrador) |
| `migrations/` | 0007 y 0008 amplían las fichas, migran clientes y asignan permisos. 0009 libera los códigos eliminados e incorpora batería y tiempo en línea |
| `templates/dispositivos/` | Pantallas de esta app |
| `tests/` | Pruebas: base de datos, concurrencia, panel y administración |

## Administración del panel · 049

- Con `change_equipo`, la ficha y el listado permiten agregar equipos a una cuenta activa o quitarlos. `cuenta` determina dónde aparecen en «Mis equipos». La ficha solo muestra `sesion_cuenta`, que identifica quién inició sesión en la app. Una cuenta inactiva o restringida ya asignada se puede conservar.
- La eliminación desde la ficha y por lote usa la misma transacción. Con `delete_equipo` se eliminan el equipo y sus sesiones y se libera su ID. Dar de baja conserva el historial y el ID.
- Eliminar desde la edición de cliente o por lote exige `delete_cliente`. Sus equipos quedan sin cliente. Versiones permite subir y eliminar borradores privados con `add_releasedraft`. Todas las eliminaciones requieren POST, CSRF y `confirmo=si`.
- Configuración y Gestor de IDs guardan solo sus propios ajustes sin sobrescribir la señal del relay.
- Las migraciones 0010 y 0011 incorporan la visibilidad del panel y la separación de cuentas. La 0012 actualiza los permisos de eliminación de [usuarios y roles](../usuarios/README.md). Las migraciones posteriores a la instalación respetan los roles eliminados.
