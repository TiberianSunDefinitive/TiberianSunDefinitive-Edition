add_executable(WheelGateTest
    "${CMAKE_CURRENT_SOURCE_DIR}/wheelgate_test.cpp"
)

target_compile_features(WheelGateTest PRIVATE cxx_std_20)

target_include_directories(WheelGateTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(WheelGateTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME wheelgate COMMAND WheelGateTest)
