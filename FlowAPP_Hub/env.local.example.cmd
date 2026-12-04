@echo off
rem ---------------------------------------------------------------------------
rem  Machine configuration for building FlowAPP Hub apps.
rem
rem  HOW TO USE
rem    1. copy this file to  env.local.cmd   (same folder)
rem    2. adjust the paths to your installation
rem
rem  env.local.cmd is NOT versioned (.gitignore): each machine has its own, and
rem  build.cmd, build.ps1 and build_and_publish.py all read this same file.
rem
rem  Syntax is cmd style:  set "NAME=VALUE"   with no spaces around the =.
rem  Lines starting with "rem" are ignored. Comment a variable out to keep the
rem  system default. Keep this file ASCII and avoid ")" inside these comments.
rem ---------------------------------------------------------------------------

rem -- ESP-IDF 6.1.x ---------------------------------------------------------
rem Folder of esp-idf, the one that has export.bat.
set "IDF_PATH=C:\esp\v6.1.1\esp-idf"

rem PowerShell profile of the IDF, a *PowerShell_profile.ps1* file under C:\Espressif\tools.
rem Used by build.ps1 and by build_and_publish.py.
set "IDF_PROFILE=C:\Espressif\tools\Microsoft.v6.1.1.PowerShell_profile.ps1"

rem Folder that CONTAINS tools and dist. Do not use C:\Espressif\tools here.
set "IDF_TOOLS_PATH=C:\Espressif"

set "IDF_PYTHON_ENV_PATH=C:\Espressif\tools\python\v6.1.1\venv"
set "ESP_ROM_ELF_DIR=C:\Espressif\tools\esp-rom-elfs\20260528"
set "OPENOCD_SCRIPTS=C:\Espressif\tools\openocd-esp32\v0.12.0-esp32-20260831\openocd-esp32\share\openocd\scripts"
set "IDF_COMPONENT_LOCAL_STORAGE_URL=file://C:\Espressif\tools"

rem -- Host ------------------------------------------------------------------
rem g++ used by the SDK font tool. IMPORTANT: path without spaces, otherwise the
rem MinGW linker cuts the path and the build fails with "file format not recognized".
set "HOST_GCC_BIN=C:\Users\Public\mingw64\bin"

rem ccache speeds up rebuilds; 0 turns it off.
set "IDF_CCACHE_ENABLE=1"

rem -- FlowLAB ---------------------------------------------------------------
rem Firmware checkout: build_and_publish.py uses it to check whether the app
rem references a symbol the firmware does not export. Without it that check is
rem skipped and a broken app can reach the hub.
set "FLOWLAB_FIRMWARE_PATH=C:\Users\Eduardo Ludgero\FlowLAB OS\Tactility"

rem Local SDK, optional. Without it the SDK comes from %USERPROFILE%\.flowlab,
rem downloaded from the CDN on the first build.
rem set "FLOWLAB_SDK_PATH=C:\Users\Eduardo Ludgero\FlowLAB OS Configs\FlowLAB-OS\_sdk"

rem Catalog base URL, optional. Default is raw.githubusercontent.com/.../main/hub
rem set "TT_CDN=https://raw.githubusercontent.com/eduardoludgero/FlowLAB-OS/main/hub"
