add_executable(TibWorkLimitTest
    "${CMAKE_CURRENT_SOURCE_DIR}/tibworklimittest.cpp"
)

target_compile_features(TibWorkLimitTest PRIVATE cxx_std_20)

target_include_directories(TibWorkLimitTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(TibWorkLimitTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME tibworklimit COMMAND TibWorkLimitTest)
