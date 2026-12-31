cmake_minimum_required(VERSION 3.22)
project(vulkan_radv_fsr LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(vulkan_radv_fsr SHARED
    src/shim_entry.cpp
    src/dispatch_table.cpp
    src/xclipse_detect.cpp
    src/shader_cache_manager.cpp
    src/config_manager.cpp
    src/fsr1_pipeline.cpp
    src/fsr_wsi_common.cpp
    src/device_hooks.cpp
    src/swapchain_khr_hooks.cpp
    src/hal_anb_hooks.cpp
    src/render_remap_hooks.cpp
    src/transfer_remap_hooks.cpp
)

target_include_directories(vulkan_radv_fsr PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/generated"
)

target_compile_definitions(vulkan_radv_fsr PRIVATE
    VK_NO_PROTOTYPES
    VK_USE_PLATFORM_ANDROID_KHR
)

target_compile_options(vulkan_radv_fsr PRIVATE
    $<$<NOT:$<CONFIG:Debug>>:-O3>
    -fvisibility=hidden
    -fvisibility-inlines-hidden
    -fno-exceptions
    -fno-rtti
    -ffunction-sections
    -fdata-sections
    -Wall
    -Wextra
    -Wpedantic
    -Werror=return-type
    -Wno-unused-parameter
)

target_link_libraries(vulkan_radv_fsr PRIVATE
    log
    dl
    m
)

target_link_options(vulkan_radv_fsr PRIVATE
    "LINKER:--version-script,${CMAKE_CURRENT_SOURCE_DIR}/exports.map"
    "LINKER:--gc-sections"
    "LINKER:--exclude-libs,ALL"
    "LINKER:-Bsymbolic"
    "LINKER:-z,max-page-size=16384"
)

set_target_properties(vulkan_radv_fsr PROPERTIES
    OUTPUT_NAME "vulkan_radv_fsr"
    LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/exports.map"
)
