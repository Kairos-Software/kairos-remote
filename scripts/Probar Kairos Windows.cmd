@echo off
setlocal
pushd "%~dp0..\motor\build\vista-x86\Release" || exit /b 1
start "" "KairosRemote.exe" --demo-local --panel http://127.0.0.1:8771 --datos "%LOCALAPPDATA%\KairosRemote\panel\prueba-interactiva"
popd
