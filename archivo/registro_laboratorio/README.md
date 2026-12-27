# Registro de instalaciones · Kairos Remote

**Decisión 013** · Desarrollo e ID propios de Kairos Remote. Las referencias solo orientan funciones. No importar identificadores, código ni servicios del ejemplo. Ver CLAUDE.md.

Abrir Kairos Remote.cmd desde la raíz. Requiere Python 3 y SQLite 3.37 o posterior. Ejecutar python -B archivo/registro_laboratorio/test_registry.py para probar en bases temporales. Ejecutar python -B archivo/registro_laboratorio/registry.py para obtener el código del perfil actual.

## Identidad
- %LOCALAPPDATA%\KairosRemote\installation.sqlite3 guarda un UUID por perfil de Windows. Mantener ese archivo al actualizar. Una instalación clonada copiando esos datos podría compartir identidad. No distribuir las bases en instaladores.
- %LOCALAPPDATA%\KairosRemote\registry.sqlite3 contiene el registro de desarrollo. Respaldar junto a la identidad. Si se pierde la base, se pierde la correspondencia. Las pruebas nunca borran registros reales.
- devices asigna 9 dígitos a cada UUID en transacción. Clave primaria de instalación, código único y reintento de colisiones. Se excluyen los tres ejemplos de la interfaz. La baja es lógica y conserva el número. No usar REPLACE.
- El lanzador pasa únicamente el código público por fragmento URL. Es editable por el usuario, solo sirve para presentación. Abrir el HTML directamente indica usar el lanzador. La invitación es una simulación local independiente.
## Para compartir el registro
Una copia local por equipo no garantiza unicidad global. Antes de probar dos equipos reales, desplegar un servicio central con base única en la VPS, por ejemplo PostgreSQL. Conservar las mismas restricciones, registrar identidad autenticada, verificar posesión antes de recuperar o cambiar una identidad y reintentar conflictos de código. No exponer la base directamente ni aceptar el fragmento como autenticación. Si el servicio falla, no inventar códigos. Mantener aceptación explícita para cada acceso. Las invitaciones reales necesitarán expiración, revocación y uso único. Probar altas concurrentes y reinicios con clientes independientes. No migrar registros locales con conflictos automáticamente.

Actualización 014 · archivo/registro_laboratorio/Central/README.md describe el nuevo laboratorio PostgreSQL independiente. Este documento sigue describiendo únicamente SQLite.
