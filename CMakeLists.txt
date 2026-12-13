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

# Pinned GameInput package. Sideload matching PC x64 runtime, no system installer.
include(FetchContent)
FetchContent_Declare(gameinput
    URL https://api.nuget.org/v3-flatcontainer/microsoft.gameinput/4.1.324/microsoft.gameinput.4.1.324.nupkg
    DOWNLOAD_NAME gameinput.zip
)
FetchContent_MakeAvailable(gameinput)
find_path(DOG_GAMEINPUT_INCLUDE NAMES v3/GameInput.h PATHS "${gameinput_SOURCE_DIR}/native/include" NO_DEFAULT_PATH REQUIRED)
find_library(DOG_GAMEINPUT_LIB NAMES GameInput PATHS "${gameinput_SOURCE_DIR}/native/lib/x64" NO_DEFAULT_PATH REQUIRED)
target_include_directories(Dogfight PRIVATE "${DOG_GAMEINPUT_INCLUDE}")
target_link_libraries(Dogfight PRIVATE "${DOG_GAMEINPUT_LIB}" d2d1 dwrite windowscodecs ole32)
foreach(runtime GameInputRedist.dll GameInputRawInputProxy.exe)
    if(NOT EXISTS "${gameinput_SOURCE_DIR}/native/bin/x64/${runtime}")
        message(FATAL_ERROR "GameInput runtime file missing: ${runtime}")
    endif()
    add_custom_command(TARGET Dogfight POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${gameinput_SOURCE_DIR}/native/bin/x64/${runtime}" "$<TARGET_FILE_DIR:Dogfight>/${runtime}")
endforeach()
enable_testing()
add_executable(DogfightMenuTests src/MenuModelTests.cpp)
add_test(NAME DogfightMenuModel COMMAND DogfightMenuTests)
add_executable(DogfightAxisTests src/AxisSettingsTests.cpp)
add_test(NAME DogfightAxisSettings COMMAND DogfightAxisTests)
add_executable(DogfightThrottleTests src/ThrottleTests.cpp)
add_test(NAME DogfightThrottleBindings COMMAND DogfightThrottleTests)
include(cmake/JSBSimIntegration.cmake)

# MERIDIAN container ship: independent Blender mesh parts, floating-body test.
add_executable(DogfightMeridianAssetTests src/ships/MeridianMeshTests.cpp)
target_include_directories(DogfightMeridianAssetTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
add_test(NAME DogfightMeridianAsset
    COMMAND DogfightMeridianAssetTests
    "${CMAKE_CURRENT_SOURCE_DIR}/assets/ships/meridian/meridian.shipmesh")
# Wake history, spray, wet hull and hull-outline checks (no GPU needed).
add_executable(DogfightMeridianWakeTests src/ships/MeridianWakeTests.cpp)
target_include_directories(DogfightMeridianWakeTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
add_test(NAME DogfightMeridianWake
    COMMAND DogfightMeridianWakeTests
    "${CMAKE_CURRENT_SOURCE_DIR}/assets/ships/meridian/meridian.shipmesh")
# F3 ship orbit camera is separately unit-tested without the DX12 renderer.
add_executable(DogfightMeridianOrbitTests src/ships/MeridianOrbitCameraTests.cpp)
target_include_directories(DogfightMeridianOrbitTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
add_test(NAME DogfightMeridianOrbit COMMAND DogfightMeridianOrbitTests)
# Always deploy changed ship geometry, even when source compilation is up-to-date.
add_custom_target(DogfightMeridianRuntimeAssets
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:Dogfight>/ships/meridian"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
      "${CMAKE_CURRENT_SOURCE_DIR}/assets/ships/meridian/meridian.shipmesh"
      "$<TARGET_FILE_DIR:Dogfight>/ships/meridian/meridian.shipmesh"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
      "${CMAKE_CURRENT_SOURCE_DIR}/assets/ships/meridian/meridian.parts.json"
      "$<TARGET_FILE_DIR:Dogfight>/ships/meridian/meridian.parts.json"
    VERBATIM)
add_dependencies(Dogfight DogfightMeridianRuntimeAssets)
