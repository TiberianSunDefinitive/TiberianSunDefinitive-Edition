add_executable(AllyBuildTest
    "${CMAKE_CURRENT_SOURCE_DIR}/allybuildtest.cpp"
)

target_compile_features(AllyBuildTest PRIVATE cxx_std_20)

target_include_directories(AllyBuildTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(AllyBuildTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME allybuild COMMAND AllyBuildTest)
