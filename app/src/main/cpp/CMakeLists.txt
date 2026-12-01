cmake_minimum_required(VERSION 3.18.1)
project("trainer")
set(CMAKE_CXX_STANDARD 17)

add_library(trainer SHARED trainer.cpp)
target_link_libraries(trainer android log EGL GLESv2)

add_executable(memhelper memhelper.cpp)
# helper falls into src/main/assets/memhelper for runtime extraction
set_target_properties(memhelper PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/../assets")
