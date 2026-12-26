# Kairos Remote - revisa que los binarios compilados puedan cargar en Windows 7 SP1.
# Comprueba la version minima de subsistema (6.01) y que no importen DLL inexistentes en Windows 7
# (UCRT api-ms-win-*, VCRUNTIME del redistribuible). No sustituye la prueba en una VM real.
param([Parameter(Mandatory = $true)][string[]]$Archivos)
$ErrorActionPreference = 'Stop'

$vswhere = 'C:\Program Files (x86)\Microsoft Visual Studio\Installer\vswhere.exe'
$vs = & $vswhere -products * -version '[17.0,18.0)' -latest -property installationPath
$dumpbin = Get-ChildItem -Path (Join-Path $vs 'VC\Tools\MSVC') -Recurse -Filter dumpbin.exe |
  Where-Object { $_.FullName -like '*Hostx64\x64*' } | Select-Object -First 1
if (-not $dumpbin) { throw 'No se encontro dumpbin de VS 2022.' }

$prohibidas = '^(api-ms-win-|ext-ms-|vcruntime|msvcp1|ucrtbase|concrt)'
$fallas = 0
foreach ($archivo in $Archivos) {
  $cabecera = & $dumpbin.FullName /headers $archivo | Select-String 'subsystem version'
  $dlls = & $dumpbin.FullName /dependents $archivo | Where-Object { $_ -match '^\s+\S+\.dll\s*$' } | ForEach-Object { $_.Trim() }
  $malas = $dlls | Where-Object { $_.ToLower() -match $prohibidas }
  $version = ($cabecera -replace '.*?([\d.]+) subsystem version.*', '$1').ToString().Trim()
  Write-Host "$archivo"
  Write-Host "  subsistema: $version  dependencias: $($dlls -join ', ')"
  if ($version -ne '6.01') { Write-Host '  FALLA: la version de subsistema debe ser 6.01'; $fallas++ }
  if ($malas) { Write-Host "  FALLA: importa DLL ausentes en Windows 7: $($malas -join ', ')"; $fallas++ }
}
if ($fallas -eq 0) { Write-Host 'OK: compatibles con la carga en Windows 7 SP1' } else { exit 1 }
