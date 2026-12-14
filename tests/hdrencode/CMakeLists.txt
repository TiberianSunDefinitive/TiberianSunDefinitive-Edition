add_executable(HdrEncodeTest
    "${CMAKE_CURRENT_SOURCE_DIR}/hdrencodetest.cpp"
)

target_compile_features(HdrEncodeTest PRIVATE cxx_std_20)

target_include_directories(HdrEncodeTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(HdrEncodeTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME hdrencode COMMAND HdrEncodeTest)
