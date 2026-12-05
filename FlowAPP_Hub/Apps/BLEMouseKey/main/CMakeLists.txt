include("$ENV{FLOWLAB_SDK_PATH}/FlowLABSDK.cmake")

file(GLOB_RECURSE SOURCE_FILES Source/*.c*)
set(L10N_DIR ../../../Libraries/AppLocalisation)

# The SDK include dir is not listed here on purpose: REQUIRES already exports it, and an absolute
# Windows path with a space ("Eduardo Ludgero") breaks cmake_parse_arguments() inside the macro.
tactility_component_register(
    SRCS ${SOURCE_FILES} ${L10N_DIR}/Source/AppLocalisation.c
    INCLUDE_DIRS ${L10N_DIR}/Include
    REQUIRES localisation-module
)
