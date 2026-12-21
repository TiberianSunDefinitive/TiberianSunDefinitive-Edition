add_executable(SiloAnimTest
    "${CMAKE_CURRENT_SOURCE_DIR}/siloanimtest.cpp"
)

target_compile_features(SiloAnimTest PRIVATE cxx_std_20)

target_include_directories(SiloAnimTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(SiloAnimTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME siloanim COMMAND SiloAnimTest)
