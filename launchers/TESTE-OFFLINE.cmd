@echo off
setlocal
cd /d "%~dp0"
echo Testes offline do scrcpy Matrix - sem ADB.
for %%T in (--testar-wifi --testar-editor --testar-ocr-local --testar-botoes) do (
  echo ==== %%T ====
  "%~dp0scrcpy.exe" %%T
  if errorlevel 1 (
    echo FALHA. Nao inicie o espelhamento.
    pause
    exit /b 1
  )
)
echo TODOS OS TESTES INTERNOS CONCLUIDOS.
pause
exit /b 0
