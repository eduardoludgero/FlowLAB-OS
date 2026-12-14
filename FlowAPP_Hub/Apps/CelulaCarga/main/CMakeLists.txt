include("$ENV{FLOWLAB_SDK_PATH}/FlowLABSDK.cmake")

file(GLOB_RECURSE SOURCE_FILES Source/*.c*)
file(GLOB_RECURSE GFX_FILES ../../../Libraries/Gfx/Source/*.c*)
set(L10N_DIR ../../../Libraries/AppLocalisation)
file(TO_CMAKE_PATH "$ENV{FLOWLAB_SDK_PATH}/Modules/platform-esp32/include" MOTOR_PLATFORM_INCLUDE)

# O include do SDK não é passado aqui de propósito: os REQUIRES já exportam os includes
# públicos dos módulos (localisation-module, graphics-module, lvgl-module). Apenas as
# bibliotecas do repositório (Gfx, AppLocalisation) precisam de INCLUDE_DIRS explícito.
# O `esp_driver_ppa` é exigido pelo Target do Gfx (PPA do ESP32-P4), mesmo quando só o
# Canvas off-screen é usado, porque o GLOB_RECURSE acima compila todos os fontes do Gfx.
tactility_component_register(
    SRCS ${SOURCE_FILES} ${GFX_FILES} ${L10N_DIR}/Source/AppLocalisation.c
    INCLUDE_DIRS ${L10N_DIR}/Include ../../../Libraries/Gfx/Include ${MOTOR_PLATFORM_INCLUDE}
    REQUIRES lvgl-module localisation-module graphics-module esp_driver_ppa esp_driver_ledc
             http-module esp_http_client mbedtls cjson-module
)
