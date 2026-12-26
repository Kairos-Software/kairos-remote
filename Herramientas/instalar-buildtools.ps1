# Kairos Remote - instala Visual Studio 2022 Build Tools para el nucleo C++ y la interfaz WPF.
# Se fija VS 2022 (MSVC v143) porque las herramientas de VS 2026 (MSVC 14.50) ya no admiten
# compilar para Windows 7. Ver DECISION-TECNOLOGIA.md.
$ErrorActionPreference = 'Stop'

$destino = 'D:\BuildTools\VS2022'
$componentes = @(
  'Microsoft.VisualStudio.Workload.VCTools',
  'Microsoft.VisualStudio.Component.VC.Tools.x86.x64',
  'Microsoft.VisualStudio.Component.VC.CMake.Project',
  'Microsoft.VisualStudio.Component.Windows11SDK.22621',
  'Microsoft.VisualStudio.Workload.ManagedDesktopBuildTools',
  'Microsoft.Net.Component.4.8.SDK',
  'Microsoft.Net.Component.4.8.TargetingPack'
)

Write-Host ''
Write-Host 'Paquete : Microsoft.VisualStudio.2022.BuildTools (origen oficial de Microsoft via winget)'
Write-Host "Destino : $destino (algunos componentes compartidos van a C:)"
Write-Host 'Descarga: aprox. 4-7 GB. Windows pedira permiso de administrador (UAC).'
Write-Host 'Licencia: https://visualstudio.microsoft.com/license-terms/vs2022-ga-diagnosticbuildtools/'
Write-Host ''
$respuesta = Read-Host 'Escribe S para aceptar la licencia de Microsoft e instalar'
if ($respuesta -ne 'S' -and $respuesta -ne 's') { Write-Host 'Cancelado. No se instalo nada.'; exit 1 }

$override = "--quiet --wait --norestart --nocache --installPath `"$destino`" " + (($componentes | ForEach-Object { "--add $_" }) -join ' ')
winget install --id Microsoft.VisualStudio.2022.BuildTools --exact --source winget --accept-package-agreements --accept-source-agreements --override $override
Write-Host ''
Write-Host "Codigo de salida de winget: $LASTEXITCODE (0 = correcto, 3010 = requiere reinicio)"
