add_executable(WaterBodyTest
    "${CMAKE_CURRENT_SOURCE_DIR}/waterbody_test.cpp"
)

target_compile_features(WaterBodyTest PRIVATE cxx_std_20)

target_include_directories(WaterBodyTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(WaterBodyTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME waterbody COMMAND WaterBodyTest)
