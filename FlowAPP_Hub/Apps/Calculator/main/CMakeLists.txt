include("$ENV{TACTILITY_SDK_PATH}/TactilitySDK.cmake")

file(GLOB_RECURSE SOURCE_FILES Source/*.c*)
set(L10N_DIR ../../../Libraries/AppLocalisation)

# The SDK's include directory is not passed here on purpose: REQUIRES below already exports
# localisation-module's public include dir. Passing ${TACTILITY_SDK_PATH} as an argument breaks on
# Windows paths such as "C:\Users\Eduardo Ludgero\...": cmake_parse_arguments() (inside
# tactility_component_register) re-parses its arguments as CMake code, so the backslash fails as an
# invalid escape ('\U') and the space splits the path in two.
tactility_component_register(
    SRCS ${SOURCE_FILES} ${L10N_DIR}/Source/AppLocalisation.c
    INCLUDE_DIRS "${L10N_DIR}/Include"
    REQUIRES localisation-module
)
