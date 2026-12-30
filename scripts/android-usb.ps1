# Instala la app Android de Kairos Remote en un celular conectado por USB y la abre (entrada 050).
# Usa adb de D:\Android\Sdk\platform-tools y los APK que deja app_movil\compilar.ps1 en
# %LOCALAPPDATA%\KairosRemote\panel\paquetes (firmados con la clave de produccion).
#
# En el celular, una sola vez: Ajustes > Acerca del telefono > tocar 7 veces "Numero de compilacion",
# despues Ajustes > Sistema > Opciones de desarrollador > "Depuracion por USB". Al conectar el cable,
# aceptar "Permitir depuracion por USB" en el celular.
#
# Uso:
#   powershell -NoProfile -ExecutionPolicy Bypass -File scripts\android-usb.ps1            (app principal)
#   powershell -NoProfile -ExecutionPolicy Bypass -File scripts\android-usb.ps1 -Control   (tambien el complemento)
#   powershell -NoProfile -ExecutionPolicy Bypass -File scripts\android-usb.ps1 -Registro  (ver el registro de la app)
param([switch]$Control, [switch]$Registro, [switch]$Compilar)
$ErrorActionPreference = 'Stop'
$raiz = Split-Path -Parent $PSScriptRoot
$adb = 'D:\Android\Sdk\platform-tools\adb.exe'
$paquetes = Join-Path $env:LOCALAPPDATA 'KairosRemote\panel\paquetes'
if (-not (Test-Path $adb)) { throw "Falta adb en $adb. Ejecutar scripts\preparar-entorno.ps1." }

if ($Compilar) {
  & (Join-Path $raiz 'app_movil\compilar.ps1') | Out-Host
  if ($LASTEXITCODE) { throw 'No se pudo compilar la app Android.' }
}

& $adb start-server | Out-Null
$lineas = @(& $adb devices | Select-Object -Skip 1 | Where-Object { $_.Trim() })
$listos = @($lineas | Where-Object { $_ -match '\tdevice$' })
$sinPermiso = @($lineas | Where-Object { $_ -match '\tunauthorized$' })
if ($sinPermiso.Count -and -not $listos.Count) {
  throw 'El celular esta conectado pero sin permiso: desbloquealo y acepta "Permitir depuracion por USB".'
}
if (-not $listos.Count) {
  throw 'No hay ningun celular conectado. Revisa el cable, la "Depuracion por USB" y el modo de USB (transferencia de archivos).'
}
if ($listos.Count -gt 1) { throw 'Hay mas de un celular conectado. Deja uno solo.' }
$serie = ($listos[0] -split "`t")[0]
$modelo = (& $adb -s $serie shell getprop ro.product.model).Trim()
$android = (& $adb -s $serie shell getprop ro.build.version.release).Trim()
Write-Host "Celular: $modelo (Android $android)"

$apks = @('KairosRemote-android.apk')
if ($Control) { $apks += 'KairosRemote-control-android.apk' }
foreach ($nombre in $apks) {
  $apk = Join-Path $paquetes $nombre
  if (-not (Test-Path $apk)) { throw "Falta $apk. Ejecutar con -Compilar o correr app_movil\compilar.ps1." }
  $esperado = (Get-Content (Join-Path $paquetes ($nombre -replace '\.apk$', '.sha256'))).Trim()
  $hash = (Get-FileHash $apk).Hash.ToLowerInvariant()
  if ($hash -ne $esperado) { throw "El SHA-256 de $nombre no coincide con su .sha256." }
  Write-Host "Instalando $nombre ..."
  $salida = & $adb -s $serie install -r $apk 2>&1 | Out-String
  if ($salida -match 'INSTALL_FAILED_UPDATE_INCOMPATIBLE') {
    throw "${nombre}: el celular tiene una version firmada con otra clave. Desinstalala una vez desde el celular y volve a ejecutar."
  }
  if ($salida -notmatch 'Success') { throw "No se pudo instalar $nombre`n$salida" }
}
& $adb -s $serie shell monkey -p ar.com.grupokairos.remote -c android.intent.category.LAUNCHER 1 | Out-Null
$version = (& $adb -s $serie shell dumpsys package ar.com.grupokairos.remote | Select-String 'versionName=' | Select-Object -First 1).ToString().Trim()
Write-Host "Kairos Remote instalada y abierta en el celular ($version)."

if ($Registro) {
  Write-Host 'Registro de la app (Ctrl+C para salir):'
  $procesoId = (& $adb -s $serie shell pidof ar.com.grupokairos.remote).Trim()
  if ($procesoId) { & $adb -s $serie logcat --pid=$procesoId } else { & $adb -s $serie logcat -s AndroidRuntime:E }
}
