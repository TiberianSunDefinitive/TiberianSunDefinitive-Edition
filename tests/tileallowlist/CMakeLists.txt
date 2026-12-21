add_executable(TileAllowlistTest
    "${CMAKE_CURRENT_SOURCE_DIR}/tileallowlisttest.cpp"
)

target_compile_features(TileAllowlistTest PRIVATE cxx_std_20)

target_include_directories(TileAllowlistTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(TileAllowlistTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME tileallowlist COMMAND TileAllowlistTest)
