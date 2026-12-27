# Kairos Remote - revisa que los binarios carguen en la version minima de Windows indicada.
#   -Minimo vista  (objetivo del producto: Windows Vista SP2, subsistema 6.00)
#   -Minimo win7   (Windows 7 SP1, subsistema 6.01)
# Comprueba la version de subsistema, DLL que no existen en esos sistemas (UCRT dinamica,
# redistribuible) y funciones importadas que aparecieron despues. No detecta funciones que se
# resuelven en ejecucion ni banderas no soportadas: la prueba definitiva es una VM real.
param(
  [Parameter(Mandatory = $true)][string[]]$Archivos,
  [ValidateSet('vista', 'win7')][string]$Minimo = 'vista'
)
$ErrorActionPreference = 'Stop'

$vswhere = 'C:\Program Files (x86)\Microsoft Visual Studio\Installer\vswhere.exe'
$vs = & $vswhere -products * -version '[17.0,18.0)' -latest -property installationPath
$dumpbin = Get-ChildItem -Path (Join-Path $vs 'VC\Tools\MSVC') -Recurse -Filter dumpbin.exe |
  Where-Object { $_.FullName -like '*Hostx64\x64*' } | Select-Object -First 1
if (-not $dumpbin) { throw 'No se encontro dumpbin de VS 2022.' }

$subsistema = if ($Minimo -eq 'vista') { '6.00' } else { '6.01' }
$prohibidas = '^(api-ms-win-|ext-ms-|vcruntime|msvcp1|ucrtbase|concrt)'
# Aparecidas en Windows 8 o posterior.
$win8 = 'GetSystemTimePreciseAsFileTime|CreateFile2|CopyFile2|GetCurrentThreadStackLimits|SetThreadInformation|' +
        'GetThreadInformation|SetProcessInformation|GetProcessInformation|WaitOnAddress|WakeByAddress\w*|' +
        'InitializeSynchronizationBarrier|EnterSynchronizationBarrier|GetOverlappedResultEx|PrefetchVirtualMemory|' +
        'GetFirmwareType|MapViewOfFileFromApp|GetPackageFamilyName|GetCurrentPackageId|' +
        'SetDefaultDllDirectories|AddDllDirectory|RemoveDllDirectory|GetDpiForMonitor|SetProcessDpiAwareness|' +
        'GetDpiForWindow|SetThreadDpiAwarenessContext|SetProcessDpiAwarenessContext|EnableNonClientDpiScaling'
# Aparecidas en Windows 7 (no existen en Vista).
$win7 = 'TryAcquireSRWLockExclusive|TryAcquireSRWLockShared|GetLogicalProcessorInformationEx|GetActiveProcessorCount|' +
        'GetMaximumProcessorCount|GetCurrentProcessorNumberEx|SetThreadGroupAffinity|GetThreadGroupAffinity|' +
        'GetNumaNodeProcessorMaskEx|QueryUnbiasedInterruptTime|SetWaitableTimerEx|RaiseFailFastException|' +
        'CreateRemoteThreadEx|PowerCreateRequest|PowerSetRequest|PowerClearRequest|K32\w+|InitializeContext|' +
        'CopyContext|LocateXStateFeature|GetEnabledXStateFeatures|SetXStateFeaturesMask|' +
        'ChangeWindowMessageFilterEx|RegisterTouchWindow|UnregisterTouchWindow|GetTouchInputInfo|' +
        'CloseTouchInputHandle|IsTouchWindow|SetGestureConfig|GetGestureInfo|QueryDisplayConfig|SetDisplayConfig|' +
        'GetDisplayConfigBufferSizes|DisplayConfigGetDeviceInfo'
$posteriores = if ($Minimo -eq 'vista') { "$win8|$win7" } else { $win8 }

$fallas = 0
# Con powershell -File la lista llega como un solo texto separado por comas.
$Archivos = $Archivos | ForEach-Object { $_ -split ',' } | Where-Object { $_.Trim() } | ForEach-Object { $_.Trim() }
foreach ($archivo in $Archivos) {
  if (-not (Test-Path $archivo)) { Write-Host "FALLA: no existe $archivo"; $fallas++; continue }
  $cabecera = & $dumpbin.FullName /headers $archivo | Select-String 'subsystem version' | Select-Object -First 1
  $dlls = & $dumpbin.FullName /dependents $archivo | Where-Object { $_ -match '^\s+\S+\.dll\s*$' } | ForEach-Object { $_.Trim() }
  $malas = $dlls | Where-Object { $_.ToLower() -match $prohibidas }
  $version = ($cabecera -replace '.*?([\d.]+) subsystem version.*', '$1').ToString().Trim()
  $importadas = & $dumpbin.FullName /imports $archivo | Where-Object { $_ -match '^\s+[0-9A-F]+\s+\w+\s*$' }
  $funciones = $importadas | Where-Object { $_ -match "^\s+[0-9A-F]+\s+($posteriores)\s*$" } | ForEach-Object { ($_ -split '\s+')[-1] }
  Write-Host "$archivo"
  Write-Host "  subsistema: $version  dependencias: $($dlls -join ', ')  funciones importadas: $($importadas.Count)"
  if ([double]$version -gt [double]$subsistema) { Write-Host "  FALLA: la version de subsistema debe ser $subsistema o menor"; $fallas++ }
  if ($malas) { Write-Host "  FALLA: importa DLL ausentes en $Minimo : $($malas -join ', ')"; $fallas++ }
  if ($funciones) { Write-Host "  FALLA: importa funciones posteriores a $Minimo : $($funciones -join ', ')"; $fallas++ }
}
if ($fallas -eq 0) { Write-Host "OK: compatibles con la carga en $Minimo" } else { Write-Host "Fallas: $fallas"; exit 1 }
