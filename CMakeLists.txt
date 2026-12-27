cmake_minimum_required(VERSION 3.20)
project(NetLab LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(CheckCXXSourceCompiles)
check_cxx_source_compiles([=[
#include <array>
#include <span>

int main() {
    constexpr std::array values{1, 2, 3};
    static_assert(std::span{values}.front() == 1);
}
]=] NETLAB_HAS_CXX20_STANDARD_LIBRARY)

if(NOT NETLAB_HAS_CXX20_STANDARD_LIBRARY)
    message(FATAL_ERROR "NetLab requires a C++20 compiler and standard library with std::span.")
endif()

add_library(netlab_core STATIC
    core/src/utils/address.cpp
    core/src/utils/checksum.cpp
    core/src/protocols/application.cpp
    core/src/protocols/tcp.cpp
    core/src/protocols/udp.cpp
    core/src/protocols/ipv4.cpp
    core/src/protocols/ethernet.cpp
    core/src/protocols/physical.cpp
    core/src/routing/rip_packet.cpp
    core/src/routing/routing_table.cpp
    core/src/routing/rip.cpp
    core/src/devices/host.cpp
    core/src/devices/router.cpp
    core/src/devices/link.cpp
    core/src/simulation/topology.cpp
    core/src/simulation/event.cpp
    core/src/simulation/engine.cpp
    core/src/simulation/inspection.cpp
)
target_include_directories(netlab_core PUBLIC core/include)
target_compile_features(netlab_core PUBLIC cxx_std_20)
if(MSVC)
    target_compile_options(netlab_core PUBLIC /utf-8 PRIVATE /W4)
else()
    target_compile_options(netlab_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(EMSCRIPTEN)
    target_compile_options(netlab_core PRIVATE -fexceptions)
    add_executable(netlab_wasm wasm/bindings.cpp)
    target_link_libraries(netlab_wasm PRIVATE netlab_core)
    target_compile_options(netlab_wasm PRIVATE -fexceptions)
    target_link_options(netlab_wasm PRIVATE
        --bind --no-entry -fexceptions
        -sMODULARIZE=1 -sEXPORT_ES6=1 -sENVIRONMENT=web -sALLOW_MEMORY_GROWTH=1
    )
    set_target_properties(netlab_wasm PROPERTIES
        OUTPUT_NAME netlab
        SUFFIX .mjs
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/frontend/public/wasm"
    )
else()
    add_executable(netlab_cli cli/main.cpp)
    target_link_libraries(netlab_cli PRIVATE netlab_core)
endif()

include(CTest)
if(BUILD_TESTING AND NOT EMSCRIPTEN)
    add_subdirectory(core/tests)
endif()
