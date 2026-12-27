add_executable(GasPuffTest
    "${CMAKE_CURRENT_SOURCE_DIR}/gaspuff_test.cpp"
)

target_compile_features(GasPuffTest PRIVATE cxx_std_20)

target_include_directories(GasPuffTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(GasPuffTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME gaspuff COMMAND GasPuffTest)
