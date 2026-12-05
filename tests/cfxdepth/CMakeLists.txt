add_executable(CfxDepthTest
    "${CMAKE_CURRENT_SOURCE_DIR}/cfxdepth_test.cpp"
)

target_compile_features(CfxDepthTest PRIVATE cxx_std_20)

target_include_directories(CfxDepthTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(CfxDepthTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME cfxdepth COMMAND CfxDepthTest)
