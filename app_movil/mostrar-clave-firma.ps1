# Muestra UNA VEZ la contrasena de la clave de firma de Android (entrada 040), para anotarla en un
# lugar seguro junto con el respaldo de %LOCALAPPDATA%\KairosRemote\firma. Solo funciona con el mismo
# usuario de Windows que la creo (DPAPI). No pegarla en chats, correos ni en el repositorio.
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Security
$archivo="$env:LOCALAPPDATA\KairosRemote\firma\clave.dpapi"
$pw=[Text.Encoding]::UTF8.GetString([Security.Cryptography.ProtectedData]::Unprotect([IO.File]::ReadAllBytes($archivo),$null,'CurrentUser'))
Write-Host "Clave: $env:LOCALAPPDATA\KairosRemote\firma\kairos-android.p12 (alias kairos)"
Write-Host "Contrasena: $pw"
