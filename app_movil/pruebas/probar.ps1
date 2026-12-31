# Pruebas del protocolo y del cliente del relay de la app Android, en la JVM de esta PC (entrada 037).
# Compila las clases sin Android con las pruebas, y ejecuta:
#   1. PruebasProtocolo: bytes identicos a relay/protocolo.py y entradas invalidas.
#   2. relay.tests.test_cliente_android: el cliente Kotlin contra el relay real en 127.0.0.1.
# Uso: powershell -NoProfile -ExecutionPolicy Bypass -File app_movil\pruebas\probar.ps1
param([switch]$KeepDb)
$ErrorActionPreference = 'Stop'
$raiz = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$env:JAVA_HOME = (Get-ChildItem 'C:\Program Files\Microsoft' -Directory -Filter 'jdk-17*')[0].FullName
$env:Path = "$env:JAVA_HOME\bin;$env:Path"
$k = "$env:LOCALAPPDATA\KairosRemote\herramientas\k26\kotlinc"
$salida = New-Item -Type Directory "$env:TEMP\kr-jvm-$([guid]::NewGuid())"
$jar = Join-Path $salida 'pruebas.jar'
$py = Join-Path $env:LOCALAPPDATA 'KairosRemote\herramientas\panel-venv\Scripts\python.exe'

$fuentes = @("$raiz\app_movil\Protocolo.kt", "$raiz\app_movil\Relay.kt", "$raiz\app_movil\Acceso.kt", "$raiz\app_movil\Gestos.kt",
             "$raiz\app_movil\Flujo.kt", "$raiz\app_movil\Equipos.kt", "$raiz\app_movil\Paquete.kt",
             "$raiz\app_movil\Historial.kt") + (Get-ChildItem "$PSScriptRoot\*.kt").FullName
java -cp "$k\lib\*" org.jetbrains.kotlin.cli.jvm.K2JVMCompiler -include-runtime -d $jar @fuentes
if ($LASTEXITCODE) { throw "Error $LASTEXITCODE al compilar" }

# Main.kt depende de Android. Tomar la constante real, sin duplicar la version en la prueba JVM.
$main = Get-Content -Raw -Encoding UTF8 -LiteralPath "$raiz\app_movil\Main.kt"
if ($main -notmatch '(?m)^const val VERSION_APP\s*=\s*"([0-9.]+)"') { throw 'No se encontro VERSION_APP' }
java "-Dfile.encoding=UTF-8" "-Dkairos.version=$($Matches[1])" -cp $jar ar.com.grupokairos.remote.PruebasProtocoloKt
if ($LASTEXITCODE) { throw "Fallan las pruebas del protocolo" }

$env:KAIROS_PRUEBA_ANDROID_JAR = $jar
$env:PYTHONIOENCODING = 'utf-8'
Push-Location $raiz
try {
  $extra = @()
  if ($KeepDb) { $extra += '--keepdb' }
  & $py manage.py test relay.tests.test_cliente_android --noinput -v 2 @extra
  if ($LASTEXITCODE) { throw "Falla el cliente Android contra el relay" }
} finally {
  Pop-Location
  Remove-Item -LiteralPath $jar -ErrorAction SilentlyContinue
  Remove-Item -LiteralPath $salida.FullName -ErrorAction SilentlyContinue
}
