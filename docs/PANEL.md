# Panel web y API de dispositivos · Kairos Remote

Django 5.2 LTS + PostgreSQL. Dominio del panel en producción **https://kairosremote.grupokairosarg.com**. Es código nuevo y no copia nada del panel de KAIROS SOPORTE (decisión 013). Los requisitos están en [REQUISITOS.md](REQUISITOS.md) §4 y §5.

## Qué funciona hoy

- **Alta automática:** `POST /api/v1/enroll`.
  - La app se registra sola y recibe su ID de 9 cifras.
  - Es idempotente: mientras exista el registro, el mismo token devuelve el mismo ID, también ante altas simultáneas.
  - Asigna el ID de forma atómica y reintenta si el número ya existe.
  - La baja es lógica. Al eliminar un registro desde el panel, PostgreSQL reserva su ID para impedir que vuelva a usarse.
- **Presencia e inventario:** `POST /api/v1/heartbeat` (cada 30 s). Nunca pisa alias ni cliente.
- **Estado del servicio:** `GET /salud/`.
- **Panel (todo gráfico, sin el administrador de Django):** diseño «Nébula» con el azul noche, el vidrio y los colores del logotipo. Se adapta a teléfonos y a monitores grandes, sin bibliotecas ni fuentes externas.
  - **Ingreso** con usuario y contraseña.
  - **Equipos:** tablero con indicadores (registrados, en línea, sin conexión y por asignar), gráficos de disponibilidad, versiones y clientes, búsqueda por alias, nombre, cliente o ID, filtros y lista que se actualiza sola cada 30 s.
  - **Ficha del equipo:** datos técnicos (incluidos CPU y RAM), alias y cliente, baja y reactivación con confirmación, y botón para copiar el ID.
  - **Gestor de IDs** (entrada 032, solo Administradores, permiso «Gestor de IDs»): todos los IDs con su estado en el relay (conectado, en sesión y con quién, sin conexión o de baja), marca y modelo, sistema, procesador, memoria, discos y usuarios. Filtros por estado y sistema, búsqueda por ID, equipo, usuario, marca o procesador, y la **configuración del relay**: aceptar sesiones nuevas, tiempo para aceptar y solicitudes por minuto. Muestra si el relay está en funcionamiento (señal cada 30 s).
  - **Ficha del equipo:** también discos con particiones y espacio libre, y los usuarios (estos solo para Administradores).
  - **Sesiones** (entrada 031): historial que registra el relay, con indicadores del día, búsqueda por ID y filtro por estado. Ver [relay/README.md](../relay/README.md).
  - **Clientes:** alta, edición, búsqueda y eliminación múltiple. Sus equipos quedan sin asignar.
  - **Versiones:** equipos por versión y carga de borradores privados (ZIP de Windows o APK). Reconstruir los ZIP locales con `python scripts/empaquetar_prueba.py` desde la raíz; apuntan a localhost y son solo de laboratorio.
  - **Descargas:** paquetes con versión, tamaño y SHA-256. La página es pública. Configuración habilita la descarga anónima. Prefiere el EXE portátil y admite ZIP de Windows y APK. Los ZIP de laboratorio se sirven solo en desarrollo.
  - **Configuración:** intervalo de señal, contacto de soporte y descargas públicas.
  - **Usuarios:** alta, edición, roles, activación y cambio de contraseña. Nadie puede desactivarse ni quitarse el acceso a Usuarios, y solo un superusuario ve o edita superusuarios.
  - **Roles y permisos:** tarjetas con lo que permite cada rol y editor con permisos en español, agrupados por área. Roles iniciales: **Técnico** (ver), **Supervisor** (ver y editar equipos y clientes) y **Administrador** (todo, incluidas bajas, configuración, usuarios y roles; migración 0005).
  - **Mi cuenta:** datos propios y cambio de contraseña.
  - `/admin/` ya no existe: devuelve 404. Los permisos se verifican en el servidor en cada vista.
- Ver [la prueba en Windows](../app_windows/README.md).

## Gestión de equipos y clientes · 039

Aplicar las migraciones de `dispositivos` en orden. `0007_clientes_y_fichas` incorpora los campos y permite nombres repetidos. `0008_numeros_permisos_y_reserva` completa los números de seis cifras, agrega permisos al Administrador existente y adapta la protección de IDs. Es irreversible. Hacer un respaldo antes de actualizar. Una coma separa «Apellido, Nombre» en los datos anteriores. Si no se distinguen las dos partes se conserva el texto completo en apellido. Los equipos y las notas mantienen su cliente.

- El número de cliente se genera al crear, con reintento ante colisiones y unicidad en la base. La cantidad de equipos se calcula al consultar e incluye las bajas. Se puede buscar por apellido, nombre, número, familia, celular o correo. Para WhatsApp, cargá el número internacional con código de país. El enlace usa solo los dígitos ingresados.
- **Equipos** muestra activos por defecto. Elegí «Desactivados» para reactivar con el mismo ID. «Mis equipos» filtra por cuenta vinculada y se puede combinar con cliente, estado y búsqueda. Vincular una cuenta no otorga permisos de administración ni de control remoto.
- «Seleccionar todos los visibles» abarca la página actual, hasta 50 filas. La actualización automática se pausa durante la selección. `POST /equipos/acciones/` y `POST /clientes/acciones/` requieren sesión, CSRF y permiso de lectura. Se rechaza el lote completo si la selección está vacía o contiene IDs repetidos, desconocidos o fuera de la página filtrada.
- Asignar o quitar cliente requiere `change_equipo`. Desactivar y reactivar requieren `dar_baja_equipo`. Eliminar exige confirmación y `delete_cliente` o `delete_equipo` según corresponda. Eliminar un cliente conserva sus equipos. Eliminar un equipo borra su ficha y sus contraseñas. El trigger reserva solo su código. Si la aplicación vuelve a darse de alta recibirá otro ID. El historial del relay protege los equipos con sesiones y en ese caso se cancela todo el lote. Se pueden desactivar.
- La ficha permite editar tipo, marca, modelo, serie, parte y las dos contraseñas con `change_equipo`. Marca y modelo parten del inventario. Los valores guardados manualmente no se sobrescriben con la señal. Dejar una contraseña vacía conserva la anterior. Guardar una contraseña en la ficha no configura el acceso en la app.

### Cifrado de fichas

Configurar `KAIROS_CLAVE_SECRETOS` antes de guardar la primera contraseña. Se puede generar fuera del repositorio con `python -c "from cryptography.fernet import Fernet; print(Fernet.generate_key().decode())"`. Conservar una copia protegida separada de la base y usar la misma clave en todos los procesos del panel. Si falta, se aplica HMAC-SHA256 con `SECRET_KEY` como clave y `kairos-remote/secretos/v1` como mensaje, codificado en Base64 URL-safe. `manage.py check --deploy` emite `dispositivos.W001` en ese caso. Una clave Fernet inválida da `dispositivos.E001`. Cambiar la clave efectiva sin volver a cifrar los datos impide leer los valores anteriores.

Cada contraseña se cifra por separado con Fernet. La ficha solo indica si hay un valor guardado. El ojo solicita una contraseña por `POST /equipos/<uuid>/contrasena/` con CSRF, `tipo=usuario` o `tipo=remoto` y los permisos `view_equipo` y `ver_contrasenas`. El servidor devuelve una respuesta sin caché y registra usuario, equipo y tipo en `dispositivos.auditoria`. El botón para copiar se habilita al revelar. La ficha vuelve a ocultar el valor después de 30 segundos o al cambiar de pestaña. El portapapeles del sistema conserva lo que se haya copiado.

### Paquetes de Descargas

En `paquetes/` se buscan `KairosRemote-windows-x86.exe` y `KairosRemote-windows-x64.exe`. Para cada arquitectura sin EXE se usa el ZIP del mismo nombre en producción o `KairosRemote-prueba-<arquitectura>.zip` en desarrollo. Android: `KairosRemote-android.apk` (`/descargas/android/`) y el complemento `KairosRemote-control-android.apk` (`/descargas/android-control/`), desde la entrada 040. Los archivos auxiliares **reemplazan** la extensión, por ejemplo `KairosRemote-windows-x64.sha256` y `KairosRemote-windows-x64.version`. Si coexisten EXE y ZIP con la misma raíz, los auxiliares deben corresponder al EXE. Solo se entrega el paquete si coincide el SHA-256. Si el EXE está dañado no se ofrece el ZIP. La versión se muestra cuando el archivo es válido. El hash no sustituye una firma digital. La página es pública y la descarga respeta Configuración y `view_equipo`.


## Ejecutar en desarrollo

Requisitos: `scripts\preparar-entorno.ps1`, que crea el entorno `panel-venv` e instala los binarios de PostgreSQL 17.

```powershell
$py = "$env:LOCALAPPDATA\KairosRemote\herramientas\panel-venv\Scripts\python.exe"
# Desde la raíz del proyecto
& $py -m pip install -r requirements.txt
& $py scripts\pg_local.py iniciar          # PostgreSQL solo en 127.0.0.1:55440
& $py manage.py migrate
& $py manage.py createsuperuser    # cuenta local de prueba
& $py manage.py runserver 127.0.0.1:8770
& $py scripts\simular_dispositivo.py       # en otra terminal: un "equipo" se da de alta y aparece en el panel
& $py manage.py relay                      # en otra terminal: relay de sesiones en 127.0.0.1:8443
```

Pruebas: `& $py manage.py test dispositivos`, o todo el proyecto con `scripts\probar-todo.ps1`.

- **Secretos de desarrollo:** se generan solos en `%LOCALAPPDATA%\KairosRemote\panel\` (`django.secret` y `pg.secret`), fuera del repositorio.
- **Base de desarrollo:** usa el proveedor `builtin C.UTF-8`, para que las búsquedas sin distinguir mayúsculas funcionen con acentos.

## Contrato de la API (lo implementan las apps de Windows y Android)

La app de Windows ([../app_windows/README.md](../app_windows/README.md)) ya lo implementa. El panel de producción debe ofrecer **TLS 1.3** con un certificado de Let's Encrypt: la app no acepta TLS 1.2 ni otras autoridades (ver DECISION-TECNOLOGIA.md, entrada 022).

| | Alta `POST /api/v1/enroll` | Señal `POST /api/v1/heartbeat` |
|---|---|---|
| Autenticación | `Authorization: Bearer <64 hex>`: 32 bytes aleatorios que la app genera una vez y guarda protegidos (DPAPI / Keystore). El servidor solo guarda su SHA-256 | Igual |
| Clave del instalador | `X-Kairos-Alta`, solo si se configura `KAIROS_CLAVE_ALTA` | No se usa |
| Cuerpo (JSON, máx. 16 KiB, todo opcional) | `nombre_equipo` (≤128), `sistema` (`windows`, `android`), `version_sistema` (≤128), `arquitectura` (`x86`, `x64`, `arm`, `arm64`, `x86_64`), `version_kairos` (≤32), `procesador` (≤128), `memoria` (≤32). Desde la entrada 032 también `fabricante` (≤64), `modelo` (≤128), `usuario_actual` (≤64), `usuarios` (hasta 32 textos de ≤64) y `discos` (ver abajo) | Igual |
| Respuesta correcta | `201` nuevo o `200` existente, con `{"codigo": 123456789, "nuevo": bool, "intervalo": 30, "cuenta": ""}` | `200` con `{"codigo": ..., "intervalo": 30, "cuenta": ""}` |
| Errores | `400` JSON o campo inválido, `401` token, `403` clave de alta o equipo dado de baja, `413` cuerpo grande, `429` límite por IP, `503` sin servicio | `400`, `401`, `403` desconocido o dado de baja, `429`, `503` |

- **`discos`** (entrada 032): hasta 16 objetos `{"modelo" ≤128, "bus" ≤16, "capacidad": bytes, "particiones": [...]}`, con hasta 32 particiones `{"unidad" ≤16, "etiqueta" ≤64, "sistema_archivos" ≤16, "total": bytes, "libre": bytes}`. Los bytes son enteros de 0 a 2⁶³−1 y `libre` no puede superar `total`. Cualquier clave desconocida, tipo distinto o texto con caracteres de control devuelve `400 campo_invalido:discos`. Los usuarios repetidos se guardan una sola vez.
- **Límites por IP**, compartidos entre procesos mediante PostgreSQL: 60 altas por hora y 600 señales por minuto. Se configuran con variables de entorno.
- **Proxies:** solo se confía en `X-Real-IP` si `REMOTE_ADDR` está en `KAIROS_PROXIES_CONFIABLES`.
- **El ID no es una credencial.** Ninguna operación acepta un ID como autorización, y estar registrado no da acceso a nada.

### Cuenta de la instalación · 039

Los cuatro POST de las apps usan `Authorization: Bearer <64 hex en minúsculas>` y JSON por HTTPS. En `enroll` y `heartbeat`, `cuenta` es el usuario vinculado o `""`. El código y el intervalo se devuelven como números.

| Operación | Cuerpo | Respuesta de ejemplo (200) |
|---|---|---|
| `POST /api/v1/vincular` | `{"usuario":"ana","clave":"clave-de-prueba"}` | `{"codigo":123456789,"intervalo":30,"cuenta":"ana","nombre":"Ana Pérez"}` |
| `POST /api/v1/desvincular` | `{}` o cuerpo vacío | `{"codigo":123456789,"intervalo":30,"cuenta":""}` |

`usuario` y `clave` son textos no vacíos de hasta 150 y 128 caracteres respectivamente. La clave se verifica con Django sin guardarla ni escribirla en el registro de actividad. El vínculo reemplaza el anterior solo si la autenticación es correcta. `nombre` contiene el nombre y apellido o, si faltan, el usuario. Desvincular es idempotente. Eliminar la cuenta también deja el vínculo vacío.

- `400` por JSON o campos inválidos, `401` por Bearer inválido o desconocido en estas dos rutas, `403` para un equipo de baja. La vinculación devuelve `403 {"error":"credenciales"}` tanto por credenciales incorrectas como por cuenta inactiva.
- `429` al superar 10 intentos de vinculación por IP o por equipo en una ventana fija de 600 segundos. Los contadores de `LimiteSolicitudes` se comparten entre procesos. También cuentan los intentos correctos. El límite no impide desvincular.
- `413` si el cuerpo excede 16 KiB y `503` si falla la base. Las respuestas usan `Cache-Control: no-store`.

## Producción (cuando el propietario lo pida)

Con `KAIROS_ENTORNO=produccion` son obligatorias:
- `KAIROS_SECRET_KEY`
- `KAIROS_DB_CLAVE`

Son opcionales:
- `KAIROS_CLAVE_SECRETOS`, recomendada para separar el cifrado de fichas de la clave de Django.
- `KAIROS_HOSTS`, por defecto `kairosremote.grupokairosarg.com`.
- `KAIROS_DB_NOMBRE`, `KAIROS_DB_USUARIO`, `KAIROS_DB_HOST` y `KAIROS_DB_PUERTO`.
- `KAIROS_CLAVE_ALTA` y `KAIROS_PROXIES_CONFIABLES`.

Se activan cookies seguras, HSTS y redirección a HTTPS. La base PostgreSQL de producción debe crearse en UTF-8, con una configuración regional que convierta mayúsculas y minúsculas Unicode (por ejemplo `es_AR.UTF-8` o `C.UTF-8` builtin). El despliegue (Gunicorn, Nginx y systemd en la VPS) se preparará en su propia etapa, sin tocar soporte.grupokairosarg.com.

## Versiones · 025
Aplicar migrate (0004). Un superusuario o un operador con view_equipo y add_releasedraft puede subir en /versiones/ un ZIP de hasta 32 MiB con bin/KairosRemote.exe y bin/kairos_core.dll, versión numérica de tres componentes y arquitectura. Los grupos Administrador existentes requieren asignación explícita del permiso. Los nuevos lo reciben al crearse.
El borrador se conserva en PostgreSQL con autor, fecha y SHA-256. La comprobación de nombres no acredita autenticidad ni arquitectura. Nunca se extrae, publica ni sirve el borrador. Para probar usar los ZIP de laboratorio generados por empaquetar_prueba.py. No distribuirlos fuera de esta PC.

### Antes del piloto VPS
Confirmar DNS de kairosremote.grupokairosarg.com, acceso SSH autorizado por clave y configuración actual del proxy, puertos y copias de seguridad. Aislar Django, PostgreSQL y usuario de servicio. Preparar secretos fuera de Git y certificado HTTPS compatible con las raíces del cliente. Probar restauración, alta, señal, panel, permisos y descarga en dos PC de ensayo. No reutilizar la cuenta local.
Crear instalador por arquitectura apuntando al dominio y almacenamiento privado con límites de carga. Firmar fuera de la VPS un manifiesto que vincule versión, arquitectura, canal y hash. Verificar firma en servidor y cliente con clave pública incorporada. Solo entonces habilitar publicación. Rechazar versiones antiguas, alteradas o incompatibles. Prever revocación, piloto y retirada.
El actualizador queda pendiente. Requiere política aceptada al instalar, estado visible, comprobación periódica con reintentos, espera de fin de sesión, sustitución recuperable, reinicio y prueba de salud. Probar cortes, falta de espacio, conservación de identidad, configuración y reversión. El código subido al repositorio no debe disparar una publicación.

## 026 · Android
Versiones acepta borradores APK con manifiesto y classes.dex, sin verificar autenticidad ni publicar. Descargas ofrece el APK generado por app_movil/compilar.ps1 y comprueba su hash. En producción solo sirve el APK colocado manualmente para el piloto restringido de despliegue/README.md.
