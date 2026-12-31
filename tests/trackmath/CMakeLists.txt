add_executable(TrackMathTest
    "${CMAKE_CURRENT_SOURCE_DIR}/trackmath_test.cpp"
)

target_compile_features(TrackMathTest PRIVATE cxx_std_20)

target_include_directories(TrackMathTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(TrackMathTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME trackmath COMMAND TrackMathTest)
