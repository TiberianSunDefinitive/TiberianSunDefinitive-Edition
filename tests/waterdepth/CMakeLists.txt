add_executable(WaterDepthTest
    "${CMAKE_CURRENT_SOURCE_DIR}/waterdepth_test.cpp"
)

target_compile_features(WaterDepthTest PRIVATE cxx_std_20)

target_include_directories(WaterDepthTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(WaterDepthTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME waterdepth COMMAND WaterDepthTest)
