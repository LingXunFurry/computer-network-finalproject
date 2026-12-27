find_package(Catch2 3.8.1 CONFIG QUIET)
if(NOT Catch2_FOUND)
    include(FetchContent)
    FetchContent_Declare(Catch2
        GIT_REPOSITORY https://github.com/catchorg/Catch2.git
        GIT_TAG v3.8.1
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(Catch2)
    list(APPEND CMAKE_MODULE_PATH "${catch2_SOURCE_DIR}/extras")
endif()

add_executable(netlab_tests protocols_test.cpp routing_test.cpp simulation_test.cpp)
target_link_libraries(netlab_tests PRIVATE netlab_core Catch2::Catch2WithMain)
include(Catch)
catch_discover_tests(netlab_tests)
