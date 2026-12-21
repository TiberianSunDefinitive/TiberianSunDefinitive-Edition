add_executable(DeployTagTest
    "${CMAKE_CURRENT_SOURCE_DIR}/deploytagtest.cpp"
)

target_compile_features(DeployTagTest PRIVATE cxx_std_20)

target_include_directories(DeployTagTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(DeployTagTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME deploytag COMMAND DeployTagTest)
