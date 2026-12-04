@echo off
setlocal
rem Builds a FlowAPP Hub app with ESP-IDF 6.1.x and the FlowLAB SDK.
rem Runs from cmd.exe or PowerShell, and is not subject to the PowerShell execution policy.
rem Usage: build.cmd <App> [architecture]
rem Example: build.cmd Calculator esp32p4
rem
rem Machine paths come from env.local.cmd, which is NOT versioned. Without it the
rem defaults below are used: they are the ones of the machine where the project was
rem set up and will not match another installation.

if "%~1"=="" goto :usage

set "APP=%~1"
set "ARCH=%~2"
if "%ARCH%"=="" set "ARCH=esp32p4"

rem -- Machine configuration -------------------------------------------------
set "ENV_FILE=%~dp0env.local.cmd"
if exist "%ENV_FILE%" goto :load_env

echo [build.cmd] env.local.cmd nao encontrado em "%~dp0".
echo [build.cmd] copie env.local.example.cmd para env.local.cmd e ajuste os caminhos.
echo [build.cmd] usando os padroes desta maquina.

rem IDF_TOOLS_PATH is the folder that CONTAINS tools and dist - idf_tools adds
rem "tools" by itself. So it must be C:\Espressif, never C:\Espressif\tools,
rem otherwise every tool looks uninstalled.
set "IDF_PATH=C:\esp\v6.1.1\esp-idf"
set "IDF_TOOLS_PATH=C:\Espressif"
set "IDF_PYTHON_ENV_PATH=C:\Espressif\tools\python\v6.1.1\venv"
set "ESP_ROM_ELF_DIR=C:\Espressif\tools\esp-rom-elfs\20260528"
set "OPENOCD_SCRIPTS=C:\Espressif\tools\openocd-esp32\v0.12.0-esp32-20260831\openocd-esp32\share\openocd\scripts"
set "IDF_COMPONENT_LOCAL_STORAGE_URL=file://C:\Espressif\tools"
set "IDF_CCACHE_ENABLE=1"
set "HOST_GCC_BIN=C:\Users\Public\mingw64\bin"
goto :env_ready

:load_env
call "%ENV_FILE%"

:env_ready
rem Host g++ used by the SDK font tool. It must live in a path without spaces,
rem otherwise the MinGW linker cuts the path and fails with "file format not recognized".
if not defined HOST_GCC_BIN goto :idf_check
if not exist "%HOST_GCC_BIN%\g++.exe" goto :idf_check
set "PATH=%HOST_GCC_BIN%;%PATH%"

:idf_check
if exist "%IDF_PATH%\export.bat" goto :activate
echo ESP-IDF not found at "%IDF_PATH%"
echo Set IDF_PATH in "%~dp0env.local.cmd".
exit /b 1

:activate
call "%IDF_PATH%\export.bat" >nul
if errorlevel 1 goto :activation_failed

cd /d "%~dp0"
python "%~dp0tt.py" app build --path "Apps\%APP%" -a %ARCH%
exit /b %ERRORLEVEL%

:activation_failed
echo Failed to activate ESP-IDF at "%IDF_PATH%"
exit /b 1

:usage
echo Usage: build.cmd ^<App^> [architecture]
echo Example: build.cmd Calculator esp32p4
exit /b 1
