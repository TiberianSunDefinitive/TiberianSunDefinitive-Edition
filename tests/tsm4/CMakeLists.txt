add_executable(Tsm4Test
    "${CMAKE_CURRENT_SOURCE_DIR}/tsm4_test.cpp"
    "${CMAKE_SOURCE_DIR}/code/zstdfile.cpp"
    "${CMAKE_SOURCE_DIR}/code/tsmfile.cpp"
)

target_compile_features(Tsm4Test PRIVATE cxx_std_20)

target_include_directories(Tsm4Test PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_link_libraries(Tsm4Test PRIVATE zstd)

set_target_properties(Tsm4Test PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME tsm4 COMMAND Tsm4Test)

add_executable(tsm4_pack
    "${CMAKE_SOURCE_DIR}/tools/tsm_compress/tsm4_pack.cpp"
    "${CMAKE_SOURCE_DIR}/code/zstdfile.cpp"
    "${CMAKE_SOURCE_DIR}/code/tsmfile.cpp"
)

target_compile_features(tsm4_pack PRIVATE cxx_std_20)

target_include_directories(tsm4_pack PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_link_libraries(tsm4_pack PRIVATE zstd)

set_target_properties(tsm4_pack PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)
