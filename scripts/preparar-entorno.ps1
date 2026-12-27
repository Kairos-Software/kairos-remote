# Kairos Remote - prepara el entorno de desarrollo en Windows. Es idempotente: instala solo lo
# que falta. Lo usan por igual Claude y ChatGPT/Codex. Detalle de cada herramienta: HERRAMIENTAS.md
#
#   powershell -NoProfile -ExecutionPolicy Bypass -File scripts\preparar-entorno.ps1
#   (agregar -SinAndroid para omitir JDK, SDK y NDK de Android)
#
# Pide confirmacion antes de aceptar licencias. Windows puede pedir permiso de administrador.
param([switch]$SinAndroid)
$ErrorActionPreference = 'Stop'

$raiz = Split-Path -Parent $PSScriptRoot
$herr = Join-Path $env:LOCALAPPDATA 'KairosRemote\herramientas'
$vsDestino = 'D:\BuildTools\VS2022'
$androidSdk = 'D:\Android\Sdk'
New-Item -ItemType Directory -Force -Path $herr | Out-Null

function Paso([string]$t) { Write-Host ''; Write-Host "== $t" -ForegroundColor Cyan }
function Confirmar([string]$texto) {
  $r = Read-Host "$texto (escribe S para continuar)"
  if ($r -ne 'S' -and $r -ne 's') { throw 'Cancelado por el usuario.' }
}
function Instalar-Winget([string]$id) {
  winget list --id $id --exact --source winget *> $null
  if ($LASTEXITCODE -eq 0) { Write-Host "  ya instalado: $id"; return }
  winget install --id $id --exact --source winget --accept-package-agreements --accept-source-agreements
  if ($LASTEXITCODE -ne 0) { throw "No se pudo instalar $id (codigo $LASTEXITCODE)" }
}

# ---- 1. Visual Studio 2022 Build Tools -------------------------------------------------------
# v143: compilador principal. v141_xp: requerido para Windows Vista (la STL de v143 exige 7+).
Paso 'Visual Studio 2022 Build Tools (C++ v143 y v141_xp)'
$componentes = @(
  'Microsoft.VisualStudio.Workload.VCTools',
  'Microsoft.VisualStudio.Component.VC.Tools.x86.x64',
  'Microsoft.VisualStudio.Component.VC.CMake.Project',
  'Microsoft.VisualStudio.Component.Windows11SDK.22621',
  'Microsoft.VisualStudio.Component.VC.v141.x86.x64',
  'Microsoft.VisualStudio.Component.WinXP'
)
$setup = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\setup.exe'
$v141xp = Join-Path $vsDestino 'MSBuild\Microsoft\VC\v150\Platforms\Win32\PlatformToolsets\v141_xp'
if (-not (Test-Path (Join-Path $vsDestino 'VC\Tools\MSVC'))) {
  Write-Host '  Se instalara Microsoft.VisualStudio.2022.BuildTools en' $vsDestino '(4-8 GB).'
  Write-Host '  Licencia: https://visualstudio.microsoft.com/license-terms/vs2022-ga-diagnosticbuildtools/'
  Confirmar 'Aceptar la licencia de Microsoft e instalar'
  $override = "--quiet --wait --norestart --nocache --installPath `"$vsDestino`" " + (($componentes | ForEach-Object { "--add $_" }) -join ' ')
  winget install --id Microsoft.VisualStudio.2022.BuildTools --exact --source winget --accept-package-agreements --accept-source-agreements --override $override
  if ($LASTEXITCODE -ne 0 -and $LASTEXITCODE -ne 3010) { throw "Fallo la instalacion de Build Tools ($LASTEXITCODE)" }
} elseif (-not (Test-Path $v141xp)) {
  Write-Host '  Se agregaran los componentes que faltan (v141 y soporte XP/Vista). Windows pedira permiso.'
  # El instalador se niega (codigo 8006) si quedan nodos de MSBuild de compilaciones anteriores.
  Get-Process -Name MSBuild, vctip, mspdbsrv -ErrorAction SilentlyContinue |
    Where-Object { $_.Path -like "$vsDestino*" } | Stop-Process -Force -ErrorAction SilentlyContinue
  $argumentos = @('modify', '--installPath', "`"$vsDestino`"", '--quiet', '--norestart', '--nocache') + ($componentes | ForEach-Object { @('--add', $_) })
  $p = Start-Process -FilePath $setup -ArgumentList $argumentos -Verb RunAs -Wait -PassThru
  if ($p.ExitCode -ne 0 -and $p.ExitCode -ne 3010) { throw "Fallo la modificacion de Build Tools ($($p.ExitCode))" }
} else {
  Write-Host '  ya instalado con v143 y v141_xp'
}

# ---- 2. Ensamblador y make (libvpx) ---------------------------------------------------------
Paso 'NASM y make (para compilar libvpx)'
Instalar-Winget 'NASM.NASM'
Instalar-Winget 'ezwinports.make'

# ---- 3. Python 3.13 y entornos aislados ---------------------------------------------------
Paso 'Python 3.13 y entorno del generador de mensajes (nanopb)'
$py313 = Join-Path $env:LOCALAPPDATA 'Programs\Python\Python313\python.exe'
if (-not (Test-Path $py313)) { Instalar-Winget 'Python.Python.3.13' }
$venvGen = Join-Path $herr 'nanopb-venv'
if (-not (Test-Path (Join-Path $venvGen 'Scripts\python.exe'))) { & $py313 -m venv $venvGen }
& (Join-Path $venvGen 'Scripts\python.exe') -m pip install --disable-pip-version-check -q --only-binary=:all: -r (Join-Path $PSScriptRoot 'requirements-generador.txt')
if ($LASTEXITCODE -ne 0) { throw 'Fallo pip en el entorno del generador' }

$reqPanel = Join-Path $raiz 'requirements.txt'
if (Test-Path $reqPanel) {
  Paso 'Entorno Python del panel web (Django)'
  $venvPanel = Join-Path $herr 'panel-venv'
  if (-not (Test-Path (Join-Path $venvPanel 'Scripts\python.exe'))) { & $py313 -m venv $venvPanel }
  & (Join-Path $venvPanel 'Scripts\python.exe') -m pip install --disable-pip-version-check -q -r $reqPanel
  if ($LASTEXITCODE -ne 0) { throw 'Fallo pip en el entorno del panel' }
}

# ---- 4. Node.js (registro central de laboratorio y herramientas web) ------------------------
Paso 'Node.js'
if (Get-Command node -ErrorAction SilentlyContinue) { Write-Host "  ya instalado: node $(node --version)" } else { Instalar-Winget 'OpenJS.NodeJS.LTS' }

# ---- 4b. PostgreSQL 17 de desarrollo (binarios embebidos, solo esta PC) ----------------------
# Los usan el registro central de laboratorio (puerto 55439) y el panel (scripts/pg_local.py, 55440).
Paso 'PostgreSQL 17 de desarrollo (binarios embebidos)'
$lab = Join-Path $env:LOCALAPPDATA 'KairosRemote\lab'
$pgCtl = Join-Path $lab 'node_modules\@embedded-postgres\windows-x64\native\bin\pg_ctl.exe'
if (Test-Path $pgCtl) { Write-Host '  ya instalado' } else {
  New-Item -ItemType Directory -Force -Path $lab | Out-Null
  npm.cmd install --prefix $lab --ignore-scripts --no-audit --no-fund '@embedded-postgres/windows-x64@17.12.0-beta.19'
  if ($LASTEXITCODE -ne 0) { throw 'Fallo la instalacion de los binarios de PostgreSQL' }
}
foreach ($carpeta in @('archivo\registro_laboratorio\Central')) {
  if (-not (Test-Path (Join-Path $raiz "$carpeta\node_modules"))) {
    Push-Location (Join-Path $raiz $carpeta); npm.cmd ci --ignore-scripts --no-audit --no-fund; Pop-Location
  }
}

# ---- 5. Android: JDK 17, SDK de linea de comandos, NDK y CMake --------------------------------
if (-not $SinAndroid) {
  Paso 'JDK 17 (Microsoft Build of OpenJDK)'
  Instalar-Winget 'Microsoft.OpenJDK.17'
  $jdk = Get-ChildItem 'C:\Program Files\Microsoft' -Directory -Filter 'jdk-17*' -ErrorAction SilentlyContinue | Sort-Object Name | Select-Object -Last 1
  if (-not $jdk) { throw 'No se encontro el JDK 17 instalado.' }
  $env:JAVA_HOME = $jdk.FullName

  Paso "SDK de Android en $androidSdk"
  $sdkmanager = Join-Path $androidSdk 'cmdline-tools\latest\bin\sdkmanager.bat'
  if (-not (Test-Path $sdkmanager)) {
    $url = 'https://dl.google.com/android/repository/commandlinetools-win-17093898_latest.zip'
    $sha1 = '967ec3b35648fec8bb5720e2745b04073767a1ce'   # repository2-3.xml oficial, cmdline-tools 24.0
    $zip = Join-Path $herr 'commandlinetools-24.0.zip'
    if (-not (Test-Path $zip)) { Invoke-WebRequest -UseBasicParsing -Uri $url -OutFile $zip }
    if ((Get-FileHash -Algorithm SHA1 $zip).Hash.ToLower() -ne $sha1) { Remove-Item $zip; throw 'Hash incorrecto de cmdline-tools' }
    $tmp = Join-Path $herr 'cmdline-tools-tmp'
    if (Test-Path $tmp) { Remove-Item -Recurse -Force $tmp }
    Expand-Archive -Path $zip -DestinationPath $tmp
    New-Item -ItemType Directory -Force -Path (Join-Path $androidSdk 'cmdline-tools') | Out-Null
    Move-Item (Join-Path $tmp 'cmdline-tools') (Join-Path $androidSdk 'cmdline-tools\latest')
    Remove-Item -Recurse -Force $tmp
  }
  # Desde cmdline-tools 24.0, sdkmanager esta obsoleto y redirige al "Android CLI" de Google
  # (cmdline-tools\latest\bin\android.exe). Se usa el CLI directamente: no pide --licenses
  # (terminos en https://developer.android.com/studio/terms), los paquetes se nombran
  # nombre/version y --no-metrics desactiva el envio de estadisticas de uso.
  Write-Host '  Terminos del SDK de Android: https://developer.android.com/studio/terms'
  $androidCli = Join-Path $androidSdk 'cmdline-tools\latest\bin\android.exe'
  $paquetes = Get-Content (Join-Path $PSScriptRoot 'android-paquetes.txt') |
    Where-Object { $_.Trim() -and -not $_.StartsWith('#') } | ForEach-Object { $_.Trim() }
  & $androidCli --no-metrics "--sdk=$androidSdk" sdk install @paquetes
  if ($LASTEXITCODE -ne 0) { throw 'Fallo la instalacion de paquetes de Android' }
}

Paso 'Verificacion final'
& (Join-Path $PSScriptRoot 'verificar-entorno.ps1')
