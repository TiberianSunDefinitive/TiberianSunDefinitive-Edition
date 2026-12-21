add_executable(DeployBrandTest
    "${CMAKE_CURRENT_SOURCE_DIR}/deploybrandtest.cpp"
)

target_compile_features(DeployBrandTest PRIVATE cxx_std_20)

target_include_directories(DeployBrandTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(DeployBrandTest PRIVATE
    OPENTS_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

set_target_properties(DeployBrandTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME deploybrand COMMAND DeployBrandTest)
