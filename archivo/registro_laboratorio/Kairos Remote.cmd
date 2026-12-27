@echo off
setlocal
pushd "%~dp0..\.."
set "device="
for /f "delims=" %%D in ('python -B archivo\registro_laboratorio\registry.py') do set "device=%%D"
if not defined device (
 echo No se pudo abrir el registro local. Comprueba Python y la base de datos.
 pause
 exit /b 1
)
set "browser=%ProgramFiles(x86)%\Microsoft\Edge\Application\msedge.exe"
if not exist "%browser%" set "browser=%ProgramFiles%\Microsoft\Edge\Application\msedge.exe"
if not exist "%browser%" set "browser=%ProgramFiles%\Google\Chrome\Application\chrome.exe"
set "page=%~dp0..\..\diseno_kairos_remote\maqueta_web\index.html"
set "url=file:///%page:\=/%#device=%device%"
if exist "%browser%" (
 start "" /max "%browser%" --app="%url%" --start-maximized
) else (
 start "" "%url%"
)
popd
