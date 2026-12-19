# ESP32-S3 主组件。平台层/驱动/业务层都在 src/ 下。

file(GLOB_RECURSE app_sources
     "${CMAKE_SOURCE_DIR}/src/*.c")

idf_component_register(
    SRCS ${app_sources}
    INCLUDE_DIRS "../include/bsp" "../include/app")
