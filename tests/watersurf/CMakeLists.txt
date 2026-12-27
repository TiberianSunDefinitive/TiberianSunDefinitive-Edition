add_executable(WaterSurfTest
    "${CMAKE_CURRENT_SOURCE_DIR}/watersurf_test.cpp"
)

target_compile_features(WaterSurfTest PRIVATE cxx_std_20)

target_include_directories(WaterSurfTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(WaterSurfTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME watersurf COMMAND WaterSurfTest)
