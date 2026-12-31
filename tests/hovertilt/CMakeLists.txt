add_executable(HoverTiltTest
    "${CMAKE_CURRENT_SOURCE_DIR}/hovertilttest.cpp"
)

target_compile_features(HoverTiltTest PRIVATE cxx_std_20)

target_include_directories(HoverTiltTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(HoverTiltTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME hovertilt COMMAND HoverTiltTest)
