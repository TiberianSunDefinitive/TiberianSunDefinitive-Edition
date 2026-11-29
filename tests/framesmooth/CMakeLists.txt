
add_executable(FrameSmoothTest
    "${CMAKE_CURRENT_SOURCE_DIR}/framesmoothtest.cpp"
)

target_compile_features(FrameSmoothTest PRIVATE cxx_std_20)

target_include_directories(FrameSmoothTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(FrameSmoothTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME framesmooth COMMAND FrameSmoothTest)
