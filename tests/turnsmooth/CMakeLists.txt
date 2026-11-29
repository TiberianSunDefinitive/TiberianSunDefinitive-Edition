
add_executable(TurnSmoothTest
    "${CMAKE_CURRENT_SOURCE_DIR}/turnsmoothtest.cpp"
)

target_compile_features(TurnSmoothTest PRIVATE cxx_std_20)

target_include_directories(TurnSmoothTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(TurnSmoothTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME turnsmooth COMMAND TurnSmoothTest)
