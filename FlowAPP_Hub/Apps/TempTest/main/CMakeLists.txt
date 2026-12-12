include("$ENV{FLOWLAB_SDK_PATH}/FlowLABSDK.cmake")

file(GLOB_RECURSE SOURCE_FILES Source/*.c*)
set(L10N_DIR ../../../Libraries/AppLocalisation)

# The SDK include path is deliberately not passed here: REQUIRES already exports the
# public include directories of lvgl-module and localisation-module. Only the repository
# libraries (AppLocalisation) need an explicit INCLUDE_DIRS entry.
tactility_component_register(
    SRCS ${SOURCE_FILES} ${L10N_DIR}/Source/AppLocalisation.c
    INCLUDE_DIRS "${L10N_DIR}/Include"
    REQUIRES lvgl-module localisation-module
)
