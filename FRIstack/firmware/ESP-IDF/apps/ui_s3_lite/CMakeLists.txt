cmake_minimum_required(VERSION 3.16)

add_compile_definitions(
    BOARD_NAME="FRISTACK_UI"
    BOARD_MCU="ESP32-S3"
    BOARD_M5STACK_CORES3_LITE=1
)

# Keep this app standalone until it has an explicit shared ui_link component.
# Pulling all components_shared in here also pulls CORE board_config because
# both boards are ESP32-S3. Use app-local ui_pins.h for CoreS3 Lite pins.
set(IDF_TARGET "esp32s3")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(ui_s3_lite)
