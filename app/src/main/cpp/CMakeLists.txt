cmake_minimum_required(VERSION 3.22.1)
project("standfade_trainer")

add_library(trainer SHARED trainer.cpp)
target_link_libraries(trainer log)
