include("$ENV{FLOWLAB_SDK_PATH}/FlowLABSDK.cmake")

file(GLOB_RECURSE SOURCE_FILES Source/*.c*)
set(L10N_DIR ../../../../Libraries/AppLocalisation)

# O include do SDK não é passado aqui de propósito: o REQUIRES abaixo já exporta o include público do
# localisation-module. Passar ${FLOWLAB_SDK_PATH} como argumento quebra em caminhos Windows com espaço
# (cmake_parse_arguments dentro de tactility_component_register reparseia os argumentos como código CMake,
# e "\U" de "C:\Users" vira escape inválido).
tactility_component_register(
    SRCS ${SOURCE_FILES} ${L10N_DIR}/Source/AppLocalisation.c
    INCLUDE_DIRS ../../common ${L10N_DIR}/Include
    REQUIRES lvgl-module localisation-module
)
