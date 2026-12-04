include("$ENV{FLOWLAB_SDK_PATH}/FlowLABSDK.cmake")

file(GLOB_RECURSE SOURCE_FILES Source/*.c*)
file(GLOB_RECURSE SFX_ENGINE_FILES ../../../Libraries/SfxEngine/Source/*.c*)

tactility_component_register(SRCS ${SOURCE_FILES} ${SFX_ENGINE_FILES} INCLUDE_DIRS ../../../Libraries/SfxEngine/Include)


# <sdk>/Libraries nao e diretorio de componente: estes includes vao direto, entre
# aspas, para nunca passarem por cmake_parse_arguments().
target_include_directories(${COMPONENT_LIB} PUBLIC "$ENV{FLOWLAB_SDK_PATH}/Libraries/FlowLABFreeRtos/Include")