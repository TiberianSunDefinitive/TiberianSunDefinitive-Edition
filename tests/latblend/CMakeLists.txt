add_executable(LatBlendTest
    "${CMAKE_CURRENT_SOURCE_DIR}/latblend_test.cpp"
)

target_compile_features(LatBlendTest PRIVATE cxx_std_20)

target_include_directories(LatBlendTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(LatBlendTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME latblend COMMAND LatBlendTest)
