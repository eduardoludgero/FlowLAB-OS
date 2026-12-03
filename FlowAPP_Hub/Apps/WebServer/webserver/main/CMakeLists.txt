include("$ENV{FLOWLAB_SDK_PATH}/FlowLABSDK.cmake")

file(GLOB_RECURSE SOURCE_FILES Source/*.c*)
set(L10N_DIR ../../../../Libraries/AppLocalisation)

tactility_component_register(
    SRCS ${SOURCE_FILES} ${L10N_DIR}/Source/AppLocalisation.c
    INCLUDE_DIRS ../../common ${L10N_DIR}/Include $ENV{FLOWLAB_SDK_PATH}/Modules/localisation-module/include
    REQUIRES lvgl-module wifi-module localisation-module
)
