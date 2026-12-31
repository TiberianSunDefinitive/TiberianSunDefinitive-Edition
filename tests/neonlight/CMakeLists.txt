add_executable(NeonLightTest
    "${CMAKE_CURRENT_SOURCE_DIR}/neonlighttest.cpp"
    "${CMAKE_SOURCE_DIR}/code/tc32/tc32.cpp"
    "${CMAKE_SOURCE_DIR}/code/zstdfile.cpp"
)

target_compile_features(NeonLightTest PRIVATE cxx_std_20)

target_include_directories(NeonLightTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_link_libraries(NeonLightTest PRIVATE zstd)

set_target_properties(NeonLightTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME neonlight COMMAND NeonLightTest)
