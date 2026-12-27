add_executable(ElevRailTest
    "${CMAKE_CURRENT_SOURCE_DIR}/elevrail_test.cpp"
)

target_compile_features(ElevRailTest PRIVATE cxx_std_20)

target_include_directories(ElevRailTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(ElevRailTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME elevrail COMMAND ElevRailTest)
