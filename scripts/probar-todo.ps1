# Kairos Remote - compila y prueba todo lo que existe hoy, igual para Claude y ChatGPT/Codex.
# Ejecutar antes de empezar a trabajar y antes de cerrar cada intervencion:
#   powershell -NoProfile -ExecutionPolicy Bypass -File scripts\probar-todo.ps1
# Sale con codigo 1 ante cualquier falla. Copiar el resumen final en CONTINUIDAD.md.
param(
  # vista-*: producto (v141_xp). win7-*: pruebas con v143.
  [string[]]$Presets = @('vista-x64', 'vista-x86', 'win7-x64', 'win7-x86')
)
$ErrorActionPreference = 'Stop'
$raiz = Split-Path -Parent $PSScriptRoot
$cmakeBin = 'D:\BuildTools\VS2022\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin'
$bash = 'C:\Program Files\Git\bin\bash.exe'
$resumen = @()
$env:MSBUILDDISABLENODEREUSE = '1'   # sin nodos residuales que bloqueen al instalador de VS
# pg_ctl espera 60 s por defecto. En esta PC Windows bloquea los WAL viejos y cada uno demora ~11 s en
# apagarse (docs/HERRAMIENTAS.md): con mas tiempo el apagado termina bien.
$env:PGCTLTIMEOUT = '300'

function Ejecutar([string]$titulo, [scriptblock]$bloque) {
  Write-Host ''
  Write-Host "== $titulo" -ForegroundColor Cyan
  & $bloque
  if ($LASTEXITCODE -ne 0) { $script:resumen += "FALLA  $titulo"; throw "Fallo: $titulo" }
  $script:resumen += "OK     $titulo"
}

try {
  # Registro local SQLite (Python) y registro central de laboratorio (Node + PostgreSQL embebido).
  Ejecutar 'Registro SQLite de laboratorio (archivo)' { Push-Location $raiz; python -B archivo\registro_laboratorio\test_registry.py; Pop-Location }
  if (Test-Path (Join-Path $raiz 'archivo\registro_laboratorio\Central\node_modules')) {
    Ejecutar 'Registro central de laboratorio (archivo, npm test)' { Push-Location (Join-Path $raiz 'archivo\registro_laboratorio\Central'); npm.cmd test; Pop-Location }
  }

  # Panel web Django: PostgreSQL de desarrollo, chequeos, migraciones al dia y pruebas.
  $pyPanel = Join-Path $env:LOCALAPPDATA 'KairosRemote\herramientas\panel-venv\Scripts\python.exe'
  $env:PYTHONIOENCODING = 'utf-8'
  Push-Location $raiz
  try {
    Ejecutar 'Panel: PostgreSQL de desarrollo' { & $pyPanel scripts\pg_local.py iniciar }
    Ejecutar 'Panel: manage.py check' { & $pyPanel manage.py check }
    Ejecutar 'Panel: migraciones al dia' { & $pyPanel manage.py makemigrations --check --dry-run }
    Ejecutar 'Panel: pruebas (manage.py test)' { & $pyPanel manage.py test --noinput proyecto dispositivos api usuarios relay }
    # App Android: APK (aapt2 + Kotlin + d8) y cliente del relay en la JVM contra el relay real (entrada 037).
    Ejecutar 'Android: compilar APK (app_movil\compilar.ps1)' { & (Join-Path $raiz 'app_movil\compilar.ps1') | Out-Host }
    Ejecutar 'Android: protocolo y cliente del relay (app_movil\pruebas\probar.ps1)' { & (Join-Path $raiz 'app_movil\pruebas\probar.ps1') | Out-Host }
  } finally { Pop-Location }

  # Motor C++: libvpx precompilada por arquitectura, luego CMake + ctest + verificacion de Windows.
  foreach ($preset in $Presets) {
    $arq = if ($preset -like '*x86') { 'x86' } else { 'x64' }
    $toolset = if ($preset -like 'vista-*') { 'v141_xp' } else { 'v143' }
    $Minimo = if ($preset -like 'vista-*') { 'vista' } else { 'win7' }
    if (-not (Test-Path (Join-Path $raiz "motor\build\deps\libvpx\$toolset-$arq\lib\vpx.lib"))) {
      Ejecutar "libvpx $toolset $arq (compilar-libvpx.sh)" { Push-Location $raiz; & $bash scripts/compilar-libvpx.sh $arq $toolset; Pop-Location }
    }
    Push-Location (Join-Path $raiz 'motor')
    try {
      Ejecutar "Motor $preset configurar" { & (Join-Path $cmakeBin 'cmake.exe') --preset $preset | Out-Host }
      Ejecutar "Motor $preset compilar" { & (Join-Path $cmakeBin 'cmake.exe') --build --preset $preset -- -m '-v:minimal' | Out-Host }
      Ejecutar "Motor $preset pruebas" { & (Join-Path $cmakeBin 'ctest.exe') --preset $preset | Out-Host }
      $bin = "build\$preset\Release"
      $archivos = (Get-ChildItem $bin -Include *.dll, *.exe -Recurse | ForEach-Object { $_.FullName }) -join ','
      Ejecutar "Motor $preset compatible con $Minimo" { & (Join-Path $PSScriptRoot 'verificar-windows.ps1') -Archivos $archivos -Minimo $Minimo }
    } finally { Pop-Location }
  }
} finally {
  Write-Host ''
  Write-Host '==== Resumen ===='
  $resumen | ForEach-Object { Write-Host $_ }
}
Write-Host 'TODO OK' -ForegroundColor Green
