cmake_minimum_required(VERSION 3.20)
project(Dogfight LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(Dogfight
    src/main.cpp
)

target_compile_definitions(Dogfight PRIVATE
    UNICODE
    _UNICODE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
)

target_link_libraries(Dogfight PRIVATE
    d3d12
    dxgi
    d3dcompiler
)
