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
