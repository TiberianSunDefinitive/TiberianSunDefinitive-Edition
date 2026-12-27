add_executable(GasGroundTest
    "${CMAKE_CURRENT_SOURCE_DIR}/gasground_test.cpp"
)

target_compile_features(GasGroundTest PRIVATE cxx_std_20)

target_include_directories(GasGroundTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(GasGroundTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME gasground COMMAND GasGroundTest)
