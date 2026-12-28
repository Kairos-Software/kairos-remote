# Kairos Remote · VPS y compatibilidad

**Decisión 013** · Desarrollo e ID propios de Kairos Remote. Las referencias solo orientan funciones. No importar identificadores, código ni servicios del ejemplo. Ver CLAUDE.md.

Servidor propio operativo según el usuario. Sin acceso ni verificación. Captura del panel de Hostinger del 2026-12-28 (entrada 032): Ubuntu 24.04 LTS, KVM 1, IP pública 85.209.92.238, acceso SSH como root, 38 reglas de firewall, copias diarias y 4 instantáneas. No asumir que los servicios de KAIROS SOPORTE están disponibles para este proyecto.

## Ficha según captura del propietario
- Hostinger (identificado por hstgr.cloud), KVM 1, São Paulo, Brasil. Ubuntu 24.04 LTS, en funcionamiento.
- 1 vCPU, 4 GB RAM, 50 GB de disco (24 GB usados), transferencia mensual 4 TB (14 GB consumidos al tomar la captura).
- Panel, últimas 24 h: CPU 19 %, memoria 56 %, tráfico entrante 2,6 MB y saliente 4,3 MB. Datos históricos, no mediciones de capacidad.
- Actividad 70 días y 12 horas. Copias diarias, 4 instantáneas y copias según panel, 38 reglas de firewall, escáner de malware no instalado. Vencimiento mostrado 2027-08-07.
- No se reproducen identificadores de acceso. Pendientes arquitectura, servicios existentes, velocidad efectiva, criterio de cómputo del tráfico y horas de uso.
- Referencias: [oferta Hostinger](https://www.hostinger.com/vps-hosting?lang=en) y [panel VPS](https://www.hostinger.com/support/5726606-how-to-use-the-vps-dashboard-in-hostinger/).

## Requisitos del panel en la VPS para la app (entrada 022)
- HTTPS con **TLS 1.3** activo (Nginx con OpenSSL 1.1.1 o posterior; Ubuntu 24.04 lo trae).
- Certificado de Let's Encrypt para kairosremote.grupokairosarg.com. La app confía solo en ISRG Root X1 y X2.
- Proxy hacia Gunicorn con `X-Real-IP`, y la IP del proxy en `KAIROS_PROXIES_CONFIABLES`.

## Relevamiento de la VPS (entrada 033, 2026-12-28, solo lectura)

Acceso: SSH como root con la clave `kairos-remote-claude@CLAUDIOA-PC`, agregada desde hPanel → Claves SSH (vive en `C:\Users\grupokairos\.ssh\kairos_remote_vps` de la PC de desarrollo, fuera del repositorio). No se instaló, reinició ni modificó nada en el servidor.

**Sistema:** Ubuntu 24.04.5, 1 CPU, 3,8 GB de RAM (1,6 GB disponibles), disco con 23 GB libres de 48 GB. Python 3.12.3, PostgreSQL 16.16 y git 2.43.

**La VPS está muy usada.** No tocar nada fuera de lo de Kairos Remote:
- Nginx propio en `/opt/nginx` (1.25.3 con RTMP; servicio `nginx-paginas`) atiende los puertos 80 y 443 de todos los sitios. El Nginx de Ubuntu está instalado, pero sin sitios.
- Más de 20 sitios con certbot (webroot `/var/www/certbot`), una docena de servicios `gunicorn-*` y `daphne-*` en 127.0.0.1:8000 a 8021, y Apache (1080/1443), MariaDB, Redis, Docker, Webmin, correo (dovecot) y BIND.
- **MeshCentral usa 7443**, además de 4433, 7080 y 7500. KAIROS SOPORTE (hbbs/hbbr) usa 21115 a 21119.
- `ufw` está inactivo y la política de iptables es ACCEPT. Lo que filtra es el **firewall de Hostinger «Nginx-RTMP»** (38 reglas, activo): acepta 22, 80, 443, 1935, 2080, 2443, 5432, 7500, 8000 a 8020, 9000, 9080, 9443, 10000, 21115 a 21117 y 41275, y descarta el resto.

**Kairos Remote ya instalado:**
- Código: clon de git de `https://github.com/Kairos-Software/kairos-remote.git` en `/proyectos-ks/kairos-remote/kairos-remote`, en el commit 9f1d5f1 (entrada 029). Archivos de root, grupo `kairosremote`.
- Entorno: `/proyectos-ks/kairos-remote/venv` con Django 5.2.20, psycopg 3.3.10 y gunicorn 26.2.0.
- Servicio `gunicorn-kairosremote` (usuario `kairosremote`, 127.0.0.1:8021, `KAIROS_ENTORNO=produccion`), activo. Su copia está en `/opt/paginas-services/`.
- Configuración en `.env` y `.env.produccion` dentro de la carpeta del código. Variables: SECRET_KEY, HOSTS, DB_*, PROXIES_CONFIABLES y CLAVE_ALTA. No hay ninguna `KAIROS_RELAY_*`.
- Base `kairosremote` con su usuario `kairosremote`. Las migraciones de esa versión están todas aplicadas.
- Sitio `/opt/nginx/conf/conf.d/kairosremote.grupokairosarg.com.conf`: HTTPS con TLS 1.2 y 1.3, límite de 10 ingresos por minuto y estáticos desde `staticfiles/`.
- Certificado `/etc/letsencrypt/live/kairosremote.grupokairosarg.com` (vence 2027-03-27). Desde afuera la app negocia TLS 1.3 y acepta la cadena (probado con el motor y las raíces de la app).

**Hecho en la entrada 034** (con instantánea de Hostinger y respaldo propio previos):
1. Código actualizado a `main` y migraciones `dispositivos 0006` y `relay 0001` a `0004` aplicadas.
2. Relay instalado como servicio `kairosremote-relay` en **8443/TCP**. El 7443 es de MeshCentral.
3. Regla Accept TCP 8443 en el firewall de Hostinger «Nginx-RTMP», aplicada.
4. Copia del certificado en `/etc/kairosremote-relay/`, con *deploy hook* de certbot.

Pasos, archivos y cómo volver atrás: [despliegue/README.md](../despliegue/README.md).

**Observaciones ajenas a Kairos Remote (no se tocaron):**
- Certificados vencidos de `grupokairosarg.com` (2026-12-26), `acceso.` y `serverpanel.`.
- PostgreSQL escucha en 0.0.0.0:5432 y el firewall de Hostinger acepta 5432 desde cualquier origen.
- Webmin (10000) también está abierto a Internet.

## Qué necesita la VPS para las sesiones (entrada 031)

Además del panel publicado (sección anterior):
- **El relay** (`manage.py relay`) como servicio de systemd, con el mismo código, base y usuario del panel. No se instala nada nuevo: Python 3 y PostgreSQL ya están.
- **Puerto 8443/TCP abierto** en el firewall del panel de Hostinger y en `ufw`. Las apps se conectan a `kairosremote.grupokairosarg.com:8443`.
- **Lectura del certificado de Let's Encrypt** del mismo dominio para el usuario del servicio. Los archivos de `/etc/letsencrypt/live` son solo de root: se copian con un *deploy hook* de certbot a una carpeta del servicio, y el relay se reinicia en cada renovación.
- No hacen falta Docker ni servidores STUN o TURN: en esta etapa todo pasa por el relay.
- **DNS:** verificado el 2026-12-28 (entrada 032) desde la PC de desarrollo: `kairosremote.grupokairosarg.com` resuelve a 85.209.92.238, la IP de la VPS.

Pasos (sin ejecutar) en [despliegue/README.md](../despliegue/README.md). Pendiente de medir: CPU, memoria y tráfico real por sesión.

## Presupuesto orientativo de retransmisión
Conexión directa: el vídeo viaja entre los equipos. El límite de señalización requiere medición aparte. Retransmisión sin recodificar: se reservan 800 GB de 4000 para otros usos y margen. Supuesto de 176 horas al mes (8 × 22). GB por sesión = Mbps medios × 0,45 × horas × sentidos contabilizados. Un flujo de pantalla entra y vuelve a salir. Confirmar con el proveedor qué tráfico descuenta.

| Mbps por sesión (supuesto) | Sesiones medias si cuenta entrada y salida | Si solo cuenta salida |
|---|---:|---:|
| 1 | 20 | 40 |
| 2 | 10 | 20 |
| 4 | 5 | 10 |

Son límites por cuota para ese horario, no máximos técnicos. A 2 Mbps y 720 h serían 2 o 4 sesiones continuas respectivamente. Probar en entorno aislado primero 5, luego 10 sesiones, midiendo CPU, RAM, latencia, pérdida y consumo real. No hay pruebas de carga realizadas.

## Objetivos de prueba
La flecha va desde quien da asistencia hacia quien la recibe. Mínimos obligatorios (propietario, entrada 015): Windows 7 SP1 y Android 7 (API 24), incluidos equipos de 32 bits. Ver DECISION-TECNOLOGIA.md. Validar también versiones recientes.

| Origen → destino | Ver pantalla | Control autorizado | Directa / vía VPS |
|---|---|---|---|
| Windows → Windows | Probado en una sola PC, con dos instancias: relay local con y sin TLS (031) y **relay de la VPS** (034) | Pendiente | Vía relay de la VPS (034); entre dos PC distintas, pendiente |
| Windows → Android | Pendiente | Pendiente | Pendiente |
| Android → Windows | Pendiente | Pendiente | Pendiente |
| Android → Android | Pendiente | Pendiente | Pendiente |

Alta automática de la app de Windows contra el panel (entrada 022):

| Sistema | Binario | Resultado |
|---|---|---|
| Windows 10 21H2 x64 (PC de desarrollo) | vista-x86 (32 bits en WOW64) y win7-x64 | Alta, señal, corte y recuperación probados contra el panel local; con TLS 1.3 mediante un proxy de pruebas |
| Windows Vista SP2 y 7 SP1 (32 y 64 bits) | vista-x86 y vista-x64 | Pendiente: requiere máquinas virtuales |

Probar aceptación, rechazo y fin de sesión desde el receptor. Registrar versiones, modelo de Android, permisos, red, latencia, consumo de ancho de banda y estabilidad con varias sesiones. Separar pruebas de visualización de las de interacción. La maqueta no acredita compatibilidad.

