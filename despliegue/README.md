# Piloto aislado · Ubuntu 24.04

Solo panel, administración, API de presencia y APK de ensayo. Sin relay, control remoto, actualización automática ni instalador. Comandos de primera instalación sin ejecutar en la VPS. Requieren Bash, sudo, Nginx del sistema como proxy y DNS A de kairosremote.grupokairosarg.com apuntando a esta VPS. Revisar AAAA, copias de seguridad y puertos 80/443. Si ya hay Docker, Apache u otro proxy ocupándolos, integrar el virtual host en ese proxy y omitir la instalación de Nginx. No tocar los otros dominios.

## PC · PowerShell desde el proyecto

Usar un alias SSH configurado con clave. Sustituir mi-vps por el alias real. No subir la carpeta completa, el laboratorio ni claves.

```powershell
git archive --format=tar --prefix=panel/ -o "$env:TEMP/panel.tar" HEAD manage.py requirements.txt proyecto dispositivos api usuarios templates static
scp "$env:TEMP/panel.tar" "$env:LOCALAPPDATA/KairosRemote/panel/paquetes/KairosRemote-prueba-android.apk" "$env:LOCALAPPDATA/KairosRemote/panel/paquetes/KairosRemote-prueba-android.sha256" mi-vps:
ssh mi-vps
```

## VPS · comprobar antes de instalar

```bash
getent hosts kairosremote.grupokairosarg.com
sudo ss -lntp
sudo nginx -T 2>/dev/null | grep server_name
df -h /
```

Continuar solo con puerto 8871 libre, sin sitio previo para el dominio y con PostgreSQL local estándar en 5432. Usar una sesión de Bash nueva. Los comandos se detienen si existen usuario, carpetas o base del piloto. No repetir tras una instalación parcial.

```bash
set -eu
cd "$HOME"
test ! -e /opt/krpilot
test ! -e /etc/krpilot.env
test ! -e /etc/nginx/sites-available/krpilot
test ! -e /etc/systemd/system/krpilot.service
sudo apt update
sudo apt install python3-venv postgresql nginx python3-certbot-nginx gunicorn
sudo useradd --system --home /opt/krpilot --shell /usr/sbin/nologin krpilot
sudo mkdir /opt/krpilot
sudo tar --no-same-owner -xf panel.tar -C /opt/krpilot
sudo mkdir /opt/krpilot/paquetes
echo "$(tr -d '\r\n' < KairosRemote-prueba-android.sha256)  KairosRemote-prueba-android.apk" | sha256sum -c -
sudo install -m 644 KairosRemote-prueba-android.{apk,sha256} /opt/krpilot/paquetes/
sudo -u postgres createuser krpilot
sudo -u postgres createdb --owner=krpilot krpilot
dbpass=$(openssl rand -hex 32)
sudo -u postgres psql -v ON_ERROR_STOP=1 <<SQL
ALTER ROLE krpilot PASSWORD '$dbpass';
SQL
sudo install -m 600 /dev/null /etc/krpilot.env
sudo tee /etc/krpilot.env >/dev/null <<ENV
KAIROS_ENTORNO=produccion
KAIROS_DB_USUARIO=krpilot
KAIROS_DB_NOMBRE=krpilot
KAIROS_DB_PUERTO=5432
KAIROS_DB_CLAVE=$dbpass
KAIROS_SECRET_KEY=$(openssl rand -hex 48)
KAIROS_PROXIES_CONFIABLES=127.0.0.1
ENV
unset dbpass
cd /opt/krpilot/panel
sudo python3 -m venv --system-site-packages ../venv
sudo ../venv/bin/pip install -r requirements.txt
sudo ../venv/bin/python -m gunicorn --version
sudo bash -c 'set -ea; source /etc/krpilot.env; ../venv/bin/python manage.py migrate; ../venv/bin/python manage.py collectstatic --noinput; ../venv/bin/python manage.py check --deploy; ../venv/bin/python manage.py createsuperuser'
sudo tee /etc/systemd/system/krpilot.service >/dev/null <<'UNIT'
[Unit]
Description=Kairos Remote piloto
After=network.target postgresql.service
[Service]
User=krpilot
WorkingDirectory=/opt/krpilot/panel
EnvironmentFile=/etc/krpilot.env
ExecStart=/opt/krpilot/venv/bin/python -m gunicorn --bind 127.0.0.1:8871 --workers 1 --threads 3 proyecto.wsgi:application
Restart=on-failure
NoNewPrivileges=true
PrivateTmp=true
[Install]
WantedBy=multi-user.target
UNIT
sudo systemctl daemon-reload
sudo systemctl enable --now krpilot
sudo systemctl status krpilot --no-pager
# Escribir las IP públicas de la PC y del móvil autorizados, una por línea.
# Si comparten salida a Internet basta una. No continuar sin configurarlas.
sudo install -m 644 /dev/null /etc/nginx/krpilot-allow.conf
sudoedit /etc/nginx/krpilot-allow.conf
# Formato por línea dentro del archivo: allow 203.0.113.10;
sudo grep -q '^allow ' /etc/nginx/krpilot-allow.conf
sudo tee /etc/nginx/sites-available/krpilot >/dev/null <<'SITE'
server {
 listen 80;
 server_name kairosremote.grupokairosarg.com;
 client_max_body_size 34m;
 location /static/ { alias /opt/krpilot/panel/staticfiles/; }
 location / {
   include /etc/nginx/krpilot-allow.conf;
   deny all;
   proxy_set_header Host $host;
   proxy_set_header X-Real-IP $remote_addr;
   proxy_set_header X-Forwarded-Proto $scheme;
   proxy_pass http://127.0.0.1:8871;
 }
}
SITE
sudo ln -s /etc/nginx/sites-available/krpilot /etc/nginx/sites-enabled/krpilot
sudo nginx -t
sudo systemctl reload nginx
sudo certbot --nginx --redirect -d kairosremote.grupokairosarg.com
# Ejecutar desde la PC permitida en otra terminal: curl.exe -fsSI https://kairosremote.grupokairosarg.com/ingresar/
sudo journalctl -u krpilot -n 20 --no-pager
```

Si pip no encuentra las versiones fijadas, detenerse y revisar requirements.txt. No exponer runserver, PostgreSQL ni 8871. Revisar alertas de check --deploy. Usar la cuenta recién creada. El piloto admite altas sin clave de instalación, limitar en el proxy a las IP de prueba antes de exponerlo. El APK depende de la confianza del sistema en el certificado, comprobar especialmente Android 7.

Descargas permite obtener el APK con sesión iniciada. Instalar en teléfono de laboratorio, abrir, verificar ID en Equipos y volver a abrir para comprobar estabilidad. Windows se prueba con los binarios propios de Release juntos (EXE y DLL), ejecutando el EXE sin --demo-local ni --panel. Los ZIP de desarrollo usan localhost y están excluidos de producción. Los borradores de Versiones no se distribuyen.

## Relay de sesiones (entrada 031, sin ejecutar)

Solo cuando el propietario lo pida y con el panel ya publicado. Usa el mismo código, entorno y archivo `/etc/krpilot.env`.

```bash
set -eu
test ! -e /etc/systemd/system/krpilot-relay.service
# Copia del certificado para el usuario del servicio, en cada renovación de certbot.
sudo install -d -m 750 -o root -g krpilot /etc/krpilot/relay
sudo tee /etc/letsencrypt/renewal-hooks/deploy/krpilot-relay.sh >/dev/null <<'HOOK'
#!/bin/sh
set -e
d=/etc/letsencrypt/live/kairosremote.grupokairosarg.com
install -m 640 -o root -g krpilot "$d/fullchain.pem" /etc/krpilot/relay/fullchain.pem
install -m 640 -o root -g krpilot "$d/privkey.pem" /etc/krpilot/relay/privkey.pem
systemctl try-restart krpilot-relay
HOOK
sudo chmod 755 /etc/letsencrypt/renewal-hooks/deploy/krpilot-relay.sh
sudo /etc/letsencrypt/renewal-hooks/deploy/krpilot-relay.sh
sudo tee -a /etc/krpilot.env >/dev/null <<'ENV'
KAIROS_RELAY_CERTIFICADO=/etc/krpilot/relay/fullchain.pem
KAIROS_RELAY_CLAVE=/etc/krpilot/relay/privkey.pem
ENV
sudo tee /etc/systemd/system/krpilot-relay.service >/dev/null <<'UNIT'
[Unit]
Description=Kairos Remote relay de sesiones
After=network.target postgresql.service
[Service]
User=krpilot
WorkingDirectory=/opt/krpilot/panel
EnvironmentFile=/etc/krpilot.env
ExecStart=/opt/krpilot/venv/bin/python manage.py relay
Restart=on-failure
NoNewPrivileges=true
PrivateTmp=true
LimitNOFILE=16384
[Install]
WantedBy=multi-user.target
UNIT
sudo systemctl daemon-reload
sudo systemctl enable --now krpilot-relay
sudo ufw allow 8443/tcp
sudo journalctl -u krpilot-relay -n 20 --no-pager
```

También hay que abrir 8443/TCP en el firewall del panel de Hostinger. Para comprobar desde la PC: `Test-NetConnection kairosremote.grupokairosarg.com -Port 8443`. Para detenerlo: `sudo systemctl stop krpilot-relay`; el panel sigue funcionando.

Para detener solo el piloto usar sudo systemctl stop krpilot. Para retirar el sitio, desvincular únicamente /etc/nginx/sites-enabled/krpilot y validar con sudo nginx -t antes de recargar. Preservar la base y el archivo de entorno.
