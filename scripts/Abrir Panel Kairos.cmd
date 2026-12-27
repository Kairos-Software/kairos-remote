@echo off
setlocal
pushd "%~dp0"
set "py=%LOCALAPPDATA%\KairosRemote\herramientas\panel-venv\Scripts\python.exe"
if not exist "%py%" (
 echo Falta preparar el entorno de desarrollo. Ver docs\HERRAMIENTAS.md.
 pause
 exit /b 1
)
"%py%" -B prueba_windows.py --abrir
if errorlevel 1 pause
popd
