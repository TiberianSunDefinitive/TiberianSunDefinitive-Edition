add_executable(MutatedMapTest
    "${CMAKE_CURRENT_SOURCE_DIR}/mutatedmaptest.cpp"
)

target_compile_features(MutatedMapTest PRIVATE cxx_std_20)

target_include_directories(MutatedMapTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(MutatedMapTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME mutatedmap COMMAND MutatedMapTest)
