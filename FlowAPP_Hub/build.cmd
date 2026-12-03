@echo off
setlocal
rem Builds a FlowAPP Hub app with ESP-IDF 6.1.1 and the Tactility SDK.
rem Runs from cmd.exe or PowerShell, and is not subject to the PowerShell execution policy.
rem Usage: build.cmd <App> [architecture]
rem Example: build.cmd Calculator esp32p4

if "%~1"=="" (
    echo Usage: build.cmd ^<App^> [architecture]
    echo Example: build.cmd Calculator esp32p4
    exit /b 1
)

set "APP=%~1"
set "ARCH=%~2"
if "%ARCH%"=="" set "ARCH=esp32p4"

rem Same locations as the ESP-IDF PowerShell profile, so export.bat finds the existing install
rem instead of the default %USERPROFILE%\.espressif
rem IDF_TOOLS_PATH is the folder that CONTAINS tools/ and dist/ (idf_tools joins "tools" itself),
rem so it must be C:\Espressif and not C:\Espressif\tools, otherwise every tool looks uninstalled.
set "IDF_PATH=C:\esp\v6.1.1\esp-idf"
set "IDF_TOOLS_PATH=C:\Espressif"
set "IDF_PYTHON_ENV_PATH=C:\Espressif\tools\python\v6.1.1\venv"
set "ESP_ROM_ELF_DIR=C:\Espressif\tools\esp-rom-elfs\20260528"
set "OPENOCD_SCRIPTS=C:\Espressif\tools\openocd-esp32\v0.12.0-esp32-20260831\openocd-esp32\share\openocd\scripts"
set "IDF_COMPONENT_LOCAL_STORAGE_URL=file://C:\Espressif\tools"
set "IDF_CCACHE_ENABLE=1"

if not exist "%IDF_PATH%\export.bat" (
    echo ESP-IDF not found at "%IDF_PATH%"
    exit /b 1
)

call "%IDF_PATH%\export.bat" >nul
if errorlevel 1 (
    echo Failed to activate ESP-IDF at "%IDF_PATH%"
    exit /b 1
)

cd /d "%~dp0"
python "%~dp0tt.py" app build --path "Apps\%APP%" -a %ARCH%
exit /b %ERRORLEVEL%
