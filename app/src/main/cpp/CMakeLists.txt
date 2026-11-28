cmake_minimum_required(VERSION 3.22.1)
project("injector_project")

add_executable(injector injector.cpp)
target_link_libraries(injector log)

add_library(cheat SHARED cheat.cpp)
target_link_libraries(cheat log)
