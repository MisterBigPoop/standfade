cmake_minimum_required(VERSION 3.22.1)

# Инжектор (исполняемый бинарник)
add_library(injector SHARED injector.cpp)
target_link_libraries(injector log)

# Чит (библиотека)
add_library(cheat SHARED cheat.cpp)
target_link_libraries(cheat log)
