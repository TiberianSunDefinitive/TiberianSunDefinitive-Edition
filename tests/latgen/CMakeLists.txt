add_executable(LatGenTest
    "${CMAKE_CURRENT_SOURCE_DIR}/latgen_test.cpp"
)

target_compile_features(LatGenTest PRIVATE cxx_std_20)

target_include_directories(LatGenTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(LatGenTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME latgen COMMAND LatGenTest)
