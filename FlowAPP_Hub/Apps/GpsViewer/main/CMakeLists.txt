include("$ENV{FLOWLAB_SDK_PATH}/FlowLABSDK.cmake")

file(GLOB_RECURSE SOURCE_FILES Source/*.c*)
set(L10N_DIR ../../../Libraries/AppLocalisation)

tactility_component_register(
    SRCS ${SOURCE_FILES} ${L10N_DIR}/Source/AppLocalisation.c
# Absolute SDK paths are not listed here: REQUIRES exports those includes, and a Windows path
# with a space ("Eduardo Ludgero") breaks cmake_parse_arguments() inside the macro.
    INCLUDE_DIRS ${L10N_DIR}/Include
    REQUIRES gps-module location-module localisation-module
)

# minmea and FlowLABFreeRtos live in <sdk>/Libraries, which is not a component directory, so they
# cannot come in through REQUIRES. Quoted in target_include_directories they never reach
# cmake_parse_arguments(), which is what broke on the space in the user path.
target_include_directories(${COMPONENT_LIB} PUBLIC "$ENV{FLOWLAB_SDK_PATH}/Libraries/minmea/include")
target_include_directories(${COMPONENT_LIB} PUBLIC "$ENV{FLOWLAB_SDK_PATH}/Libraries/FlowLABFreeRtos/Include")
