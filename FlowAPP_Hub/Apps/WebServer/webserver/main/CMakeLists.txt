include("$ENV{FLOWLAB_SDK_PATH}/FlowLABSDK.cmake")

file(GLOB_RECURSE SOURCE_FILES Source/*.c*)
set(L10N_DIR ../../../../Libraries/AppLocalisation)

tactility_component_register(
    SRCS ${SOURCE_FILES} ${L10N_DIR}/Source/AppLocalisation.c
# Absolute SDK paths are not listed here: REQUIRES exports those includes, and a Windows path
# with a space ("Eduardo Ludgero") breaks cmake_parse_arguments() inside the macro.
    INCLUDE_DIRS ../../common ${L10N_DIR}/Include
    REQUIRES lvgl-module wifi-module localisation-module
)
