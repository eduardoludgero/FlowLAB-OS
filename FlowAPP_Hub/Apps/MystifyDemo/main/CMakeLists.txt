include("$ENV{FLOWLAB_SDK_PATH}/FlowLABSDK.cmake")

file(GLOB_RECURSE SOURCE_FILES Source/*.c*)
file(GLOB_RECURSE GFX_FILES ../../../Libraries/Gfx/Source/*.c*)
file(GLOB_RECURSE INPUT_FILES ../../../Libraries/Input/Source/*.c*)

set(L10N_DIR ../../../Libraries/AppLocalisation)

tactility_component_register(
    SRCS ${SOURCE_FILES} ${GFX_FILES} ${INPUT_FILES} ${L10N_DIR}/Source/AppLocalisation.c
    INCLUDE_DIRS "Include" ../../../Libraries/Gfx/Include ../../../Libraries/Input/Include ${L10N_DIR}/Include
    REQUIRES graphics-module esp_driver_ppa localisation-module
)


# <sdk>/Libraries nao e diretorio de componente: estes includes vao direto, entre
# aspas, para nunca passarem por cmake_parse_arguments().
target_include_directories(${COMPONENT_LIB} PUBLIC "$ENV{FLOWLAB_SDK_PATH}/Libraries/FlowLABFreeRtos/Include")