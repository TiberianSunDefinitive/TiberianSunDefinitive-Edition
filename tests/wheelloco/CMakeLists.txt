add_executable(WheelLocoTest
    "${CMAKE_CURRENT_SOURCE_DIR}/wheellocotest.cpp"
    "${CMAKE_SOURCE_DIR}/code/ilocos_i.c"
)

target_compile_features(WheelLocoTest PRIVATE cxx_std_20)

target_include_directories(WheelLocoTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(WheelLocoTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME wheelloco COMMAND WheelLocoTest)
