@echo off
setlocal
cd /d "%~dp0"
"%~dp0scrcpy.exe" --testar-editor
"%~dp0scrcpy.exe" --testar-ocr-local
"%~dp0scrcpy.exe" --testar-botoes
pause
