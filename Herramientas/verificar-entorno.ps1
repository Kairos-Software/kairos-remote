# Kairos Remote - muestra las herramientas instaladas y sus versiones. Sale con codigo 1 si falta
# alguna obligatoria. No instala nada (para eso: preparar-entorno.ps1).
param([switch]$SinAndroid)
$ErrorActionPreference = 'Continue'
$faltan = 0
$herr = Join-Path $env:LOCALAPPDATA 'KairosRemote\herramientas'

function Fila([string]$nombre, [string]$valor, [bool]$ok) {
  $estado = if ($ok) { 'OK   ' } else { 'FALTA' }
  if (-not $ok) { $script:faltan++ }
  Write-Host ("  [{0}] {1,-28} {2}" -f $estado, $nombre, $valor)
}

$vs = 'D:\BuildTools\VS2022'
$msvc = Get-ChildItem (Join-Path $vs 'VC\Tools\MSVC') -Directory -ErrorAction SilentlyContinue | Select-Object -Last 1
Fila 'MSVC v143' ($(if ($msvc) { $msvc.Name } else { '' })) ([bool]$msvc)
$xp = Test-Path (Join-Path $vs 'MSBuild\Microsoft\VC\v150\Platforms\Win32\PlatformToolsets\v141_xp')
Fila 'Toolset v141_xp (Vista)' '' $xp
$cmake = Join-Path $vs 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
Fila 'CMake (Build Tools)' ($(if (Test-Path $cmake) { (& $cmake --version | Select-Object -First 1) } else { '' })) (Test-Path $cmake)
$nasm = 'C:\Program Files\NASM\nasm.exe'
Fila 'NASM' ($(if (Test-Path $nasm) { (& $nasm -v) } else { '' })) (Test-Path $nasm)
$make = Join-Path $env:LOCALAPPDATA 'Microsoft\WinGet\Links\make.exe'
Fila 'make' ($(if (Test-Path $make) { (& $make --version | Select-Object -First 1) } else { '' })) (Test-Path $make)
$bash = 'C:\Program Files\Git\bin\bash.exe'
Fila 'Git Bash' ($(git --version)) (Test-Path $bash)
$pyGen = Join-Path $herr 'nanopb-venv\Scripts\python.exe'
$pyOk = Test-Path $pyGen
$pyVer = if ($pyOk) { (& $pyGen -c "import google.protobuf, grpc_tools; print('protobuf', google.protobuf.__version__)") } else { '' }
Fila 'Python generador nanopb' $pyVer ($pyOk -and $LASTEXITCODE -eq 0)
$pyPanel = Join-Path $herr 'panel-venv\Scripts\python.exe'
$panelVer = if (Test-Path $pyPanel) { (& $pyPanel -c "import django, psycopg; print('Django', django.get_version(), '/ psycopg', psycopg.__version__)") } else { '' }
Fila 'Python del panel (Django)' $panelVer ((Test-Path $pyPanel) -and $LASTEXITCODE -eq 0)
$pg = Join-Path $env:LOCALAPPDATA 'KairosRemote\lab\node_modules\@embedded-postgres\windows-x64\native\bin\pg_ctl.exe'
Fila 'PostgreSQL 17 de desarrollo' '' (Test-Path $pg)
$node = Get-Command node -ErrorAction SilentlyContinue
Fila 'Node.js' ($(if ($node) { node --version } else { '' })) ([bool]$node)

if (-not $SinAndroid) {
  $jdk = Get-ChildItem 'C:\Program Files\Microsoft' -Directory -Filter 'jdk-17*' -ErrorAction SilentlyContinue | Select-Object -Last 1
  Fila 'JDK 17' ($(if ($jdk) { $jdk.Name } else { '' })) ([bool]$jdk)
  $sdk = 'D:\Android\Sdk'
  Fila 'Android cmdline-tools' '' (Test-Path (Join-Path $sdk 'cmdline-tools\latest\bin\sdkmanager.bat'))
  Fila 'Android NDK r29' '' (Test-Path (Join-Path $sdk 'ndk\29.0.14206865'))
  Fila 'Android platform 36' '' (Test-Path (Join-Path $sdk 'platforms\android-36'))
  Fila 'Android CMake 3.31.6' '' (Test-Path (Join-Path $sdk 'cmake\3.31.6'))
}

Write-Host ''
if ($faltan -eq 0) { Write-Host 'Entorno completo.' -ForegroundColor Green; exit 0 }
Write-Host "Faltan $faltan herramientas: ejecutar Herramientas\preparar-entorno.ps1" -ForegroundColor Yellow
exit 1
