add_executable(EnvSound
    "${CMAKE_CURRENT_SOURCE_DIR}/envsoundtest.cpp"
)

target_compile_features(EnvSound PRIVATE cxx_std_20)

target_include_directories(EnvSound PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(EnvSound PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME envsound COMMAND EnvSound)
