include("$ENV{FLOWLAB_SDK_PATH}/FlowLABSDK.cmake")

file(GLOB_RECURSE SOURCE_FILES Source/*.c*)
tactility_component_register(
    SRCS ${SOURCE_FILES}
    INCLUDE_DIRS ../../common
    REQUIRES http-module wifi-module
)
