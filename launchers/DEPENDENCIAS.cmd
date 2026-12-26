@echo off
setlocal EnableExtensions EnableDelayedExpansion
cd /d "%~dp0"
cls
echo VERIFICAR E INSTALAR DEPENDENCIAS
echo.
set "MISSING="
for %%F in (scrcpy.exe adb.exe AdbWinApi.dll AdbWinUsbApi.dll SDL2.dll avcodec-59.dll avformat-59.dll avutil-57.dll swresample-4.dll swscale-6.dll msys-usb-1.0.dll scrcpy-server) do (
 if not exist "%~dp0%%F" (
  echo FALTANDO: %%F
  set "MISSING=1"
 )
)
if defined MISSING (
 echo Extraia novamente o ZIP COMPLETO em nova pasta.
 echo Nao baixe DLLs avulsas de sites desconhecidos.
 pause
 exit /b 1
)
echo Arquivos de runtime presentes.
"%~dp0scrcpy.exe" --version
if errorlevel 1 (
 echo O cliente nao iniciou. Verifique o erro do Windows.
 pause
 exit /b 1
)
echo Dependencias principais OK no teste de inicializacao.
echo.
set "TESS="
if exist "%ProgramFiles%\Tesseract-OCR\tesseract.exe" set "TESS=%ProgramFiles%\Tesseract-OCR\tesseract.exe"
if not defined TESS if exist "%LOCALAPPDATA%\Programs\Tesseract-OCR\tesseract.exe" set "TESS=%LOCALAPPDATA%\Programs\Tesseract-OCR\tesseract.exe"
if defined TESS goto checkocr
echo Tesseract OCR opcional nao encontrado nas pastas esperadas.
echo Ele permite reconhecimento de texto por imagem. O espelhamento basico nao precisa dele.
echo A instalacao usa internet e pode solicitar permissao do Windows.
choice /c SN /n /m "Deseja instalar Tesseract OCR gratuito pelo WinGet? [S/N] "
if not errorlevel 1 exit /b 0
if errorlevel 2 exit /b 0
where winget.exe >nul 2>&1
if errorlevel 1 (
 echo WinGet indisponivel. Baixe o instalador no repositorio oficial:
 echo https://github.com/tesseract-ocr/tesseract/releases
 pause
 exit /b 1
)
echo Selecione os idiomas Portugues e Ingles no instalador, se disponiveis.
winget install --id tesseract-ocr.tesseract --exact --source winget --interactive
if errorlevel 1 (
 echo Instalacao nao concluida. Consulte a mensagem acima.
 pause
 exit /b 1
)
echo Instalacao retornou sucesso. Verifique novamente em seguida.
if exist "%ProgramFiles%\Tesseract-OCR\tesseract.exe" set "TESS=%ProgramFiles%\Tesseract-OCR\tesseract.exe"
if not defined TESS if exist "%LOCALAPPDATA%\Programs\Tesseract-OCR\tesseract.exe" set "TESS=%LOCALAPPDATA%\Programs\Tesseract-OCR\tesseract.exe"
if not defined TESS (
 echo Tesseract ainda nao encontrado nas pastas esperadas. Confira o local de instalacao.
 pause
 exit /b 1
)
:checkocr
echo Verificando idiomas por e eng e OCR local...
"!TESS!" --list-langs
"%~dp0scrcpy.exe" --testar-ocr-local
if errorlevel 1 (
 echo OCR INCOMPLETO. Confirme que os idiomas por e eng foram instalados.
 echo Instrucoes oficiais: https://tesseract-ocr.github.io/tessdoc/Installation.html
 pause
 exit /b 1
)
echo OCR e dependencias verificadas com sucesso.
pause
exit /b 0
