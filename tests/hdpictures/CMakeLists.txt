add_executable(HdPicturesTest
    "${CMAKE_CURRENT_SOURCE_DIR}/hdpicturestest.cpp"
    "${CMAKE_SOURCE_DIR}/code/tc32/tc32.cpp"
    "${CMAKE_SOURCE_DIR}/code/tc32/tc_registry.cpp"
    "${CMAKE_SOURCE_DIR}/code/zstdfile.cpp"
)

target_compile_features(HdPicturesTest PRIVATE cxx_std_20)

target_include_directories(HdPicturesTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_link_libraries(HdPicturesTest PRIVATE zstd)

set_target_properties(HdPicturesTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME hdpictures COMMAND HdPicturesTest)
