@echo off
setlocal EnableExtensions EnableDelayedExpansion
cd /d "%~dp0"
:menu
"%~dp0scrcpy.exe" --estado-perfil-wifi >nul 2>&1
if errorlevel 1 goto primeira
cls
echo ==========================================
echo SCRCPY MATRIX CELULAR - TESTE PRIVADO
echo ==========================================
echo [1] Conectar via cabo USB
echo [2] Conectar via Wi-Fi
echo [3] Configurar Wi-Fi novamente (via cabo)
echo [4] Testes offline
echo [5] Tutorial de conexao
echo [6] Verificar e instalar dependencias
echo [7] Desativar depuracao Wi-Fi
echo [8] Sair
choice /c 12345678 /n /m "Escolha uma opcao: "
set "SELECTED=!errorlevel!"
if "!SELECTED!"=="1" (
 "%~dp0scrcpy.exe" --conectar-usb-celular
 if errorlevel 1 goto fail
 goto menu
)
if "!SELECTED!"=="2" (
 "%~dp0scrcpy.exe" --conectar-wifi-celular
 if errorlevel 1 goto fail
 goto menu
)
if "!SELECTED!"=="3" (
 "%~dp0scrcpy.exe" --configurar-wifi-celular
 if errorlevel 1 goto fail
 goto menu
)
if "!SELECTED!"=="4" goto testes
if "!SELECTED!"=="5" goto tutorial
if "!SELECTED!"=="6" goto dependencias
if "!SELECTED!"=="7" (
 "%~dp0scrcpy.exe" --desativar-wifi-celular
 pause
 goto menu
)
exit /b 0
:primeira
cls
echo ==========================================
echo SCRCPY MATRIX CELULAR - PRIMEIRA CONEXAO
echo ==========================================
echo Conecte o celular por cabo USB de dados.
echo Ative a Depuracao USB nas Opcoes do desenvolvedor.
echo No Android, autorize o seu notebook e marque
echo "Sempre permitir deste computador" se confiar nele.
echo.
echo [1] Conectar via cabo USB
echo.
echo H - Tutorial de conexao   D - Dependencias
echo T - Testes offline        S - Sair
choice /c 1HDTS /n /m "Escolha 1 para conectar: "
set "SELECTED=!errorlevel!"
if "!SELECTED!"=="1" (
 "%~dp0scrcpy.exe" --conectar-inicial-celular
 if errorlevel 1 goto fail
 goto menu
)
if "!SELECTED!"=="2" goto tutorial
if "!SELECTED!"=="3" goto dependencias
if "!SELECTED!"=="4" goto testes
exit /b 0
:testes
call "%~dp0TESTE-OFFLINE.cmd"
goto menu
:tutorial
cls
type "%~dp0COMO-CONECTAR.txt"
echo.
pause
goto menu
:dependencias
call "%~dp0DEPENDENCIAS.cmd"
goto menu
:fail
echo Falha de conexao ou cancelamento. Nenhum outro aparelho sera escolhido.
echo Confirme cabo, depuracao e autorizacao do celular.
pause
goto menu
