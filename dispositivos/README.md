# dispositivos/ · Equipos, clientes, versiones y configuración

App de Django con los datos centrales del panel.

| Archivo | Qué hace |
|---|---|
| `models.py` | `Equipo` (cada instalación, con su ID de 9 cifras que nunca cambia ni se reutiliza), `Cliente`, `ServerConfig`, `ReleaseDraft` y `LimiteSolicitudes` |
| `servicios.py` | Lógica del alta automática y de la señal: ID atómico, reintento ante colisiones y límites por IP |
| `vistas.py` | Tablero de Equipos (indicadores, gráficos, búsqueda y filtros), ficha del equipo, baja y reactivación |
| `management_views.py` | Clientes, Versiones (borradores privados), Descargas y Configuración |
| `forms.py` | Formularios de filtros y de la ficha |
| `apps.py` | Roles iniciales (Técnico, Supervisor y Administrador) |
| `migrations/` | Cambios de la base de datos. La 0002 agrega el trigger que impide cambiar o borrar IDs |
| `templates/dispositivos/` | Pantallas de esta app |
| `tests/` | Pruebas: base de datos, concurrencia, panel y administración |
