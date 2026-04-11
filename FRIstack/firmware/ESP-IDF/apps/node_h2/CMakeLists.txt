# The following five lines of boilerplate have to be in your project's
# CMakeLists in this exact order for cmake to work correctly
cmake_minimum_required(VERSION 3.16)

add_compile_definitions(
    BOARD_NAME="FRISTACK_NODE"
    BOARD_MCU="ESP32-H2"
)

set(EXTRA_COMPONENT_DIRS
    "../../components_shared"
)
set(IDF_TARGET "esp32h2")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(node_h2)
