# Despliegue · VPS de producción (Ubuntu 24.04, Hostinger)

Instalación real de Kairos Remote en la VPS, relevada en la entrada 033 y completada en la 034. La VPS aloja **muchos otros sitios y servicios** (Nginx propio con RTMP, MeshCentral, KAIROS SOPORTE, una docena de paneles Django, correo, bases de datos y Docker). Solo se tocan las piezas de Kairos Remote que figuran acá.

Antes de cualquier cambio: instantánea en hPanel («Snapshots y backups → Crear snapshot», dura un día) y respaldo propio (paso 1).

## Qué hay instalado

| Pieza | Dónde |
|---|---|
| Código (clon de `https://github.com/Kairos-Software/kairos-remote.git`, rama `main`) | `/proyectos-ks/kairos-remote/kairos-remote`. Archivos de root, grupo `kairosremote` |
| Entorno de Python 3.12 | `/proyectos-ks/kairos-remote/venv` |
| Configuración (no está en git) | `.env` (`KAIROS_ENTORNO`) y `.env.produccion` (secreto de Django, base, hosts, proxies, clave de alta y `KAIROS_RELAY_*`), modo 640, grupo `kairosremote` |
| Panel | Servicio `gunicorn-kairosremote` (usuario `kairosremote`, 127.0.0.1:8021). Copia de la unidad en `/opt/paginas-services/` |
| Relay de sesiones | Servicio `kairosremote-relay` (usuario `kairosremote`, `manage.py relay`, **0.0.0.0:8443**, TLS 1.3). Copia de la unidad en `/opt/paginas-services/` |
| Sitio web | `/opt/nginx/conf/conf.d/kairosremote.grupokairosarg.com.conf`, en el Nginx propio (`nginx-paginas`, 1.25.3). No se usa el Nginx de Ubuntu |
| Base | PostgreSQL 16, base y usuario `kairosremote` |
| Certificado | `/etc/letsencrypt/live/kairosremote.grupokairosarg.com`. El relay usa una copia en `/etc/kairosremote-relay/` (640, grupo `kairosremote`) que renueva el hook `/etc/letsencrypt/renewal-hooks/deploy/kairosremote-relay.sh` |
| Firewall | El que filtra es el de Hostinger, «Nginx-RTMP» (hPanel → VPS → Seguridad → Firewall); `ufw` está inactivo. Kairos Remote usa 443 (panel) y **8443/TCP** (relay, regla agregada en la entrada 034). Después de agregar una regla hay que pulsar **«Aplicar cambios»**. **Además, en la VPS corre `firewalld`** (zona `public`): desde la entrada 050 el 8443/TCP está en su configuración permanente. Si después de un reinicio las apps quedan en «Conectando con el servicio de sesiones…», revisar `firewall-cmd --zone=public --list-ports` y, si falta, `firewall-cmd --zone=public --add-port=8443/tcp` y lo mismo con `--permanent` (sin `--reload`, que reinicia las reglas de Docker de los otros sitios) |
| Respaldos propios | `/root/respaldos-kairosremote/` (volcado de la base, copias de los `.env` y commit anterior) |

**Puertos ocupados por otros servicios (no usar):** 7443, 4433, 7080 y 7500 (MeshCentral); 21115 a 21119 (KAIROS SOPORTE); 8000 a 8021 (otros paneles); 9000, 9080 y 9443 (Nginx).

## Acceso

SSH como root con clave: `ssh -i ~/.ssh/kairos_remote_vps root@85.209.92.238`. La clave se agrega o se revoca en hPanel → VPS → Configuración → Claves SSH.

## Paso 1 · Respaldo propio (antes de actualizar)

```bash
set -eu
D=/root/respaldos-kairosremote; APP=/proyectos-ks/kairos-remote/kairos-remote; T=$(date +%Y%m%d-%H%M%S)
install -d -m 700 "$D"
sudo -u postgres pg_dump --format=custom kairosremote > "$D/kairosremote-$T.dump"
cp -p "$APP/.env" "$D/env-$T"; cp -p "$APP/.env.produccion" "$D/env.produccion-$T"
git -C "$APP" rev-parse HEAD > "$D/commit-$T.txt"; chmod 600 "$D"/*
pg_restore --list "$D/kairosremote-$T.dump" | grep -c "TABLE DATA"
```

## Paso 2 · Actualizar el panel (después de un push a `main`)

```bash
set -eu
APP=/proyectos-ks/kairos-remote/kairos-remote; PY=/proyectos-ks/kairos-remote/venv/bin/python
cd "$APP"
git fetch --quiet origin && git merge --ff-only origin/main
/proyectos-ks/kairos-remote/venv/bin/pip install --quiet -r requirements.txt
sudo -u kairosremote env KAIROS_ENTORNO=produccion "$PY" manage.py migrate --noinput
KAIROS_ENTORNO=produccion "$PY" manage.py collectstatic --noinput
sudo -u kairosremote env KAIROS_ENTORNO=produccion "$PY" manage.py check --deploy
systemctl restart gunicorn-kairosremote kairosremote-relay
curl -s -H "Host: kairosremote.grupokairosarg.com" -H "X-Forwarded-Proto: https" http://127.0.0.1:8021/salud/
```

`check --deploy` informa W005 y W021 (HSTS en subdominios y precarga): son intencionales, para no afectar a los otros sitios del dominio. Reiniciar el relay corta las sesiones en curso: las apps se reconectan solas.

**Entrada 042:** la migración `dispositivos.0009` no tiene vuelta atrás: libera los IDs reservados y agrega batería y presencia. Hacer el respaldo del paso 1 antes.

**Entrada 041 (Windows 0.5.0):** el relay negocia `FEATURE_FLOW` y reenvía VIDEO_ACK y CURSOR. Conviene actualizarlo antes de publicar los `.exe` 0.5.0. Un relay anterior no reenvía el campo `features`: las apps nuevas funcionan igual, pero con el modo anterior.

## Publicar la app en Descargas (entrada 035)

Descargas lee `/proyectos-ks/kairos-remote/paquetes/`. En producción solo sirve `KairosRemote-windows-x86.exe` y `KairosRemote-windows-x64.exe` (un solo ejecutable portable, desde la entrada 039; si no están, los `.zip` de antes) y, desde la entrada 040, `KairosRemote-android.apk` y `KairosRemote-control-android.apk` (el complemento de control), cada uno con su `.sha256`. Si el hash no coincide, el paquete no se ofrece. El `.version` es opcional y se muestra como «Versión 0.1.0». Los ZIP de laboratorio (`-prueba-x86`, `-prueba-x64`) apuntan a la PC de desarrollo y producción nunca los sirve.

En la PC, con probar-todo en TODO OK:

```powershell
& $py scripts\empaquetar_produccion.py        # deja los .exe en %LOCALAPPDATA%\KairosRemote\publicar
scp -i $HOME\.ssh\kairos_remote_vps "$env:LOCALAPPDATA\KairosRemote\publicar\KairosRemote-windows-*" root@85.209.92.238:/root/subida-paquetes/
# APK (app_movil\compilar.ps1 lo deja con su .sha256; el .version se escribe a mano, por ejemplo 0.2.0)
scp -i $HOME\.ssh\kairos_remote_vps "$env:LOCALAPPDATA\KairosRemote\panel\paquetes\KairosRemote-*android.*" root@85.209.92.238:/root/subida-paquetes/
```

En la VPS:

```bash
cd /root/subida-paquetes
for z in KairosRemote-windows-*.exe KairosRemote-android.apk KairosRemote-control-android.apk; do echo "$(tr -d '\r\n' < "${z%.*}.sha256")  $z" | sha256sum -c -; done
install -m 640 -o root -g kairosremote KairosRemote-windows-* KairosRemote-*android.* /proyectos-ks/kairos-remote/paquetes/
```

No hace falta reiniciar: el panel lee los archivos en cada visita. Las descargas públicas (sin ingresar) se activan en el panel, en Configuración → «Permitir descargas públicas». **Están activadas desde la entrada 036**: cualquiera baja la app desde `https://kairosremote.grupokairosarg.com/descargas/`.

## Contraseñas de equipos cifradas (entrada 039)

El panel guarda la contraseña de usuario y la de acceso remoto de cada equipo cifradas con Fernet (`cryptography`). La clave está en `.env.produccion` como `KAIROS_CLAVE_SECRETOS`. Se generó en la VPS en la entrada 039, sin mostrarla:

```bash
/proyectos-ks/kairos-remote/venv/bin/python -c "from cryptography.fernet import Fernet; print('KAIROS_CLAVE_SECRETOS=' + Fernet.generate_key().decode())" >> .env.produccion
```

**Si se pierde o se cambia esa clave, las contraseñas guardadas no se pueden leer.** Está incluida en los respaldos del paso 1 (copia de `.env.produccion`). La migración `dispositivos.0008` no tiene vuelta atrás: para volver a una versión anterior hay que restaurar el volcado de la base.

## Relay de sesiones (instalado en la entrada 034)

Variables agregadas al final de `.env.produccion`:

```
KAIROS_RELAY_ESCUCHAR=0.0.0.0
KAIROS_RELAY_PUERTO=8443
KAIROS_RELAY_CERTIFICADO=/etc/kairosremote-relay/fullchain.pem
KAIROS_RELAY_CLAVE=/etc/kairosremote-relay/privkey.pem
```

Unidad `/etc/systemd/system/kairosremote-relay.service`:

```ini
[Unit]
Description=Kairos Remote: relay de sesiones (manage.py relay, TLS 1.3, puerto 8443)
After=network.target postgresql.service gunicorn-kairosremote.service

[Service]
User=kairosremote
Group=kairosremote
WorkingDirectory=/proyectos-ks/kairos-remote/kairos-remote
Environment="PATH=/proyectos-ks/kairos-remote/venv/bin"
Environment="DJANGO_SETTINGS_MODULE=proyecto.settings"
Environment="KAIROS_ENTORNO=produccion"
ExecStart=/proyectos-ks/kairos-remote/venv/bin/python manage.py relay
Restart=on-failure
RestartSec=5
LimitNOFILE=16384
NoNewPrivileges=true
PrivateTmp=true

[Install]
WantedBy=multi-user.target
```

Hook de certbot `/etc/letsencrypt/renewal-hooks/deploy/kairosremote-relay.sh`. Certbot ejecuta los hooks con cada renovación, de cualquier dominio: este solo actúa con el de Kairos Remote.

```sh
#!/bin/sh
set -e
L=/etc/letsencrypt/live/kairosremote.grupokairosarg.com
case "${RENEWED_LINEAGE:-$L}" in "$L") ;; *) exit 0 ;; esac
install -m 640 -o root -g kairosremote "$L/fullchain.pem" /etc/kairosremote-relay/fullchain.pem
install -m 640 -o root -g kairosremote "$L/privkey.pem" /etc/kairosremote-relay/privkey.pem
systemctl try-restart kairosremote-relay.service || true
```

## Comprobar

- Desde la PC:
  - `curl.exe -s https://kairosremote.grupokairosarg.com/salud/` → `{"estado": "ok"}`.
  - `openssl s_client -connect kairosremote.grupokairosarg.com:8443 -tls1_3` → `Protocol: TLSv1.3` y `Verify return code: 0`.
- En el panel, con un usuario Administrador: **Gestor de IDs** → «Relay de sesiones: En funcionamiento» (señal cada 30 s).
- En la VPS:
  - `systemctl is-active gunicorn-kairosremote kairosremote-relay`;
  - `journalctl -u kairosremote-relay -n 30` (conexiones y sesiones, sin tokens).

## Volver atrás

1. `git -C /proyectos-ks/kairos-remote/kairos-remote checkout <commit guardado en commit-*.txt>`. Las migraciones nuevas no se revierten solas: para eso se restaura la base con `pg_restore --clean -d kairosremote <volcado>` como `postgres`.
2. Si el relay causa problemas: `systemctl disable --now kairosremote-relay`. El panel sigue funcionando sin él.
3. Restaurar la instantánea de Hostinger vuelve **toda** la VPS, con todos sus sitios, al momento en que se tomó: es el último recurso.
