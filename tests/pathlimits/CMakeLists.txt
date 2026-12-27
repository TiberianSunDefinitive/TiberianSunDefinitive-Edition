add_executable(PathLimitsTest
    "${CMAKE_CURRENT_SOURCE_DIR}/pathlimitstest.cpp"
)

target_compile_features(PathLimitsTest PRIVATE cxx_std_20)

target_include_directories(PathLimitsTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(PathLimitsTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME pathlimits COMMAND PathLimitsTest)
