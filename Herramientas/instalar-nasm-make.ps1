# Kairos Remote - instala NASM (ensamblador, BSD-2) y make (ezwinports 4.4.1, GPL-3.0),
# necesarios para compilar libvpx. Origen: paquetes oficiales de winget.
$ErrorActionPreference = 'Continue'
winget install --id NASM.NASM --exact --source winget --accept-package-agreements --accept-source-agreements
Write-Host "NASM: codigo $LASTEXITCODE"
winget install --id ezwinports.make --exact --source winget --accept-package-agreements --accept-source-agreements
Write-Host "make: codigo $LASTEXITCODE"
