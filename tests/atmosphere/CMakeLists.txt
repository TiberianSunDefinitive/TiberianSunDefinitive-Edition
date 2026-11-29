add_executable(AtmosphereTest
    "${CMAKE_CURRENT_SOURCE_DIR}/atmosphere_test.cpp"
)

target_compile_features(AtmosphereTest PRIVATE cxx_std_20)

target_include_directories(AtmosphereTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(AtmosphereTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME atmosphere COMMAND AtmosphereTest)
