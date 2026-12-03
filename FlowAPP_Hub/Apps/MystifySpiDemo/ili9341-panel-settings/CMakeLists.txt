# tactility-cmakelists-version: 1
cmake_minimum_required(VERSION 3.20)

if (NOT DEFINED ENV{FLOWLAB_SDK_PATH})
    message(FATAL_ERROR "FLOWLAB_SDK_PATH environment variable is not set")
endif()

get_filename_component(FLOWLAB_SDK_PATH "$ENV{FLOWLAB_SDK_PATH}" ABSOLUTE)
include("${FLOWLAB_SDK_PATH}/FlowLABSDK.cmake")

tactility_project_pre(flowlab.mystifyspidemo.ili9341-panel-settings)
project(flowlab.mystifyspidemo.ili9341-panel-settings)
tactility_project_post(flowlab.mystifyspidemo.ili9341-panel-settings)
