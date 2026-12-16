add_executable(ScenVarsTest
    "${CMAKE_CURRENT_SOURCE_DIR}/scenvarstest.cpp"
)

target_compile_features(ScenVarsTest PRIVATE cxx_std_20)

target_include_directories(ScenVarsTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(ScenVarsTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME scenvars COMMAND ScenVarsTest)
