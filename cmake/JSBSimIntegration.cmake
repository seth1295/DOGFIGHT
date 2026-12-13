# DOGFIGHT native JSBSim v1.2.4 DLL integration (Debug build).
set(DOG_JSBSIM_SOURCE "${CMAKE_SOURCE_DIR}/build/_deps/jsbsim-src")
set(DOG_JSBSIM_BINARY "${CMAKE_SOURCE_DIR}/build/jsbsim-v124/src/Debug")
if(NOT EXISTS "${DOG_JSBSIM_BINARY}/JSBSim.lib")
  message(FATAL_ERROR "JSBSim import library missing. Build pinned DLL first.")
endif()
add_library(DogflightDynamics STATIC src/flight/FlightDynamics.cpp)
target_include_directories(DogflightDynamics PUBLIC "${CMAKE_SOURCE_DIR}/src/flight")
target_include_directories(DogflightDynamics PRIVATE "${DOG_JSBSIM_SOURCE}/src")
target_link_libraries(DogflightDynamics PUBLIC "${DOG_JSBSIM_BINARY}/JSBSim.lib")
add_executable(DogfightFlightSmoke src/flight/FlightSmoke.cpp)
target_link_libraries(DogfightFlightSmoke PRIVATE DogflightDynamics)
add_custom_command(TARGET DogfightFlightSmoke POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
  "${DOG_JSBSIM_BINARY}/JSBSim.dll" "$<TARGET_FILE_DIR:DogfightFlightSmoke>/JSBSim.dll")
add_test(NAME DogflightJSBSimSmoke COMMAND DogfightFlightSmoke "${CMAKE_SOURCE_DIR}/assets/jsbsim")

target_link_libraries(Dogfight PRIVATE DogflightDynamics)
add_custom_command(TARGET Dogfight POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${DOG_JSBSIM_BINARY}/JSBSim.dll" "$<TARGET_FILE_DIR:Dogfight>/JSBSim.dll"
  COMMAND ${CMAKE_COMMAND} -E copy_directory
    "${CMAKE_SOURCE_DIR}/assets/jsbsim" "$<TARGET_FILE_DIR:Dogfight>/jsbsim")

# Package only the runtime shader binaries needed by DOGFIGHT.
add_custom_command(TARGET Dogfight POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:Dogfight>/shaders"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${CMAKE_SOURCE_DIR}/build/ocean_vs.cso"
    "${CMAKE_SOURCE_DIR}/build/ocean_ps.cso"
    "${CMAKE_SOURCE_DIR}/build/hsky_vs.cso"
    "${CMAKE_SOURCE_DIR}/build/hsky_ps.cso"
    "$<TARGET_FILE_DIR:Dogfight>/shaders"
  VERBATIM)

# Editable HLSL sources are centralized in src/Shaders. Copy them even when
# Dogfight.exe itself is up to date so shader edits take effect next launch.
# Compiled ocean/sky .cso binaries remain packaged by the existing command.
add_custom_target(DogfightShaderSources
  COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:Dogfight>/shaders"
  COMMAND ${CMAKE_COMMAND} -E copy_directory
    "${CMAKE_SOURCE_DIR}/src/Shaders"
    "$<TARGET_FILE_DIR:Dogfight>/shaders"
  VERBATIM)
add_dependencies(Dogfight DogfightShaderSources)

# Recorded DOGFIGHT audio assets. Retain CREDITS.txt alongside the audio.
add_custom_command(TARGET Dogfight POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory
    "${CMAKE_SOURCE_DIR}/assets/audio/jet-recordings"
    "$<TARGET_FILE_DIR:Dogfight>/audio/jet-recordings"
  VERBATIM)

add_test(NAME DogfightAudioIdlePackaged
  COMMAND ${CMAKE_COMMAND} -E compare_files
    "${CMAKE_SOURCE_DIR}/assets/audio/jet-recordings/idle.f32"
    "$<TARGET_FILE_DIR:Dogfight>/audio/jet-recordings/idle.f32")
add_test(NAME DogfightAudioPowerPackaged
  COMMAND ${CMAKE_COMMAND} -E compare_files
    "${CMAKE_SOURCE_DIR}/assets/audio/jet-recordings/power.f32"
    "$<TARGET_FILE_DIR:Dogfight>/audio/jet-recordings/power.f32")
add_executable(DogfightFlightDiagnostic src/flight/FlightDiagnostic.cpp)
target_include_directories(DogfightFlightDiagnostic PRIVATE "${DOG_JSBSIM_SOURCE}/src")
target_link_libraries(DogfightFlightDiagnostic PRIVATE "${DOG_JSBSIM_BINARY}/JSBSim.lib")
add_custom_command(TARGET DogfightFlightDiagnostic POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
  "${DOG_JSBSIM_BINARY}/JSBSim.dll" "$<TARGET_FILE_DIR:DogfightFlightDiagnostic>/JSBSim.dll")

# Check actual JSBSim nose-up/nose-down response and airborne initial conditions.
add_executable(DogfightFlightHandlingTests src/flight/FlightHandlingTests.cpp)
target_link_libraries(DogfightFlightHandlingTests PRIVATE DogflightDynamics)
add_custom_command(TARGET DogfightFlightHandlingTests POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${DOG_JSBSIM_BINARY}/JSBSim.dll" "$<TARGET_FILE_DIR:DogfightFlightHandlingTests>/JSBSim.dll")
add_test(NAME DogfightFlightHandling COMMAND DogfightFlightHandlingTests "${CMAKE_SOURCE_DIR}/assets/jsbsim")
# Deterministic pitch-envelope regression harness. Never linked into the game.
add_executable(DogfightPitchEnvelope src/flight/PitchEnvelopeTest.cpp)
target_include_directories(DogfightPitchEnvelope PRIVATE "${DOG_JSBSIM_SOURCE}/src")
target_link_libraries(DogfightPitchEnvelope PRIVATE "${DOG_JSBSIM_BINARY}/JSBSim.lib")
add_custom_command(TARGET DogfightPitchEnvelope POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${DOG_JSBSIM_BINARY}/JSBSim.dll" "$<TARGET_FILE_DIR:DogfightPitchEnvelope>/JSBSim.dll")

# Keep DLL-side aircraft configuration current even when no C++ is recompiled.
# In particular, editing an XML file must update the packaged game on the next build.
add_custom_target(DogflightRuntimeAircraftAssets
  COMMAND ${CMAKE_COMMAND} -E copy_directory
    "${CMAKE_SOURCE_DIR}/assets/jsbsim" "$<TARGET_FILE_DIR:Dogfight>/jsbsim"
  VERBATIM)
add_dependencies(Dogfight DogflightRuntimeAircraftAssets)

# Deterministic aerodynamic/control-envelope regression (both aircraft; 100-350 kt).
add_test(NAME DogfightPitchEnvelopeControl
  COMMAND DogfightPitchEnvelope "${CMAKE_SOURCE_DIR}/assets/jsbsim")
