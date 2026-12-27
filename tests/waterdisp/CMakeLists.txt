add_executable(WaterDispTest
    "${CMAKE_CURRENT_SOURCE_DIR}/waterdisptest.cpp"
)

target_compile_features(WaterDispTest PRIVATE cxx_std_20)

target_include_directories(WaterDispTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(WaterDispTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME waterdisp COMMAND WaterDispTest)
