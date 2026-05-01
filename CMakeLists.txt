cmake_minimum_required(VERSION 3.15)
project(dbms CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_compile_options(-Wall -Wextra -Wpedantic)

file(GLOB_RECURSE SRC src/*.cpp)
add_executable(dbms main.cpp ${SRC})
target_include_directories(dbms PRIVATE include)