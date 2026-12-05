add_executable(WaterMaskTest
    "${CMAKE_CURRENT_SOURCE_DIR}/watermask_test.cpp"
)

target_compile_features(WaterMaskTest PRIVATE cxx_std_20)

target_include_directories(WaterMaskTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(WaterMaskTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME watermask COMMAND WaterMaskTest)
