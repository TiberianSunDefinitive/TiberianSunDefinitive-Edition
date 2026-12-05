
add_executable(BarrelTip
    "${CMAKE_CURRENT_SOURCE_DIR}/barreltiptest.cpp"
)

target_compile_features(BarrelTip PRIVATE cxx_std_20)

target_include_directories(BarrelTip PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(BarrelTip PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME barreltip COMMAND BarrelTip)
