@echo off
setlocal
pushd "%~dp0Registro\Central"
node run.mjs
if errorlevel 1 (
 echo No se pudo verificar el ID central. No se ha usado un ID local de reemplazo.
 pause
)
popd
