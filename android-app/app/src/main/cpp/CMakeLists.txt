cmake_minimum_required(VERSION 3.22.1)
project(radv_xclipse_gpu_probe LANGUAGES CXX)

add_library(gpu_probe SHARED gpu_probe.cpp)

target_compile_features(gpu_probe PRIVATE cxx_std_20)
target_compile_options(gpu_probe PRIVATE
    $<$<NOT:$<CONFIG:Debug>>:-O2>
    -Wall
    -Wextra
    -fvisibility=hidden
    -fno-exceptions
    -fno-rtti
    -ffunction-sections
    -fdata-sections
)

find_library(LOG_LIB log)
find_library(DL_LIB dl)

target_link_libraries(gpu_probe PRIVATE
    ${LOG_LIB}
    ${DL_LIB}
)

set_target_properties(gpu_probe PROPERTIES
    LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/gpu_probe.map"
)

target_link_options(gpu_probe PRIVATE
    "LINKER:--version-script,${CMAKE_CURRENT_SOURCE_DIR}/gpu_probe.map"
    -Wl,--exclude-libs,ALL
    -Wl,-Bsymbolic
    -Wl,--gc-sections
    -Wl,-z,max-page-size=16384
)

add_library(hardware SHARED hardware_stub.cpp)

target_compile_features(hardware PRIVATE cxx_std_20)
target_compile_options(hardware PRIVATE
    $<$<NOT:$<CONFIG:Debug>>:-O2>
    -Wall
    -Wextra
    -fvisibility=hidden
    -fno-exceptions
    -fno-rtti
    -ffunction-sections
    -fdata-sections
)

target_link_libraries(hardware PRIVATE
    ${LOG_LIB}
)

set_target_properties(hardware PROPERTIES
    LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/hardware.map"
)

target_link_options(hardware PRIVATE
    -Wl,-soname,libhardware.so
    "LINKER:--version-script,${CMAKE_CURRENT_SOURCE_DIR}/hardware.map"
    -Wl,--exclude-libs,ALL
    -Wl,-Bsymbolic
    -Wl,--gc-sections
    -Wl,-z,max-page-size=16384
)
