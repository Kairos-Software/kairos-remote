@echo off
rem Instala Kairos Remote y el complemento de control en el celular conectado por USB (entrada 050).
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0android-usb.ps1" -Control
pause
