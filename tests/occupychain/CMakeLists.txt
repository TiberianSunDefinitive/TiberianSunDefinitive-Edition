add_executable(OccupyChainTest
    "${CMAKE_CURRENT_SOURCE_DIR}/occupychaintest.cpp"
)

target_compile_features(OccupyChainTest PRIVATE cxx_std_20)

target_include_directories(OccupyChainTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(OccupyChainTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME occupychain COMMAND OccupyChainTest)
