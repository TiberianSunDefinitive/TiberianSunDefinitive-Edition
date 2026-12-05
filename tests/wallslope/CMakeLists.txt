add_executable(WallSlopeTest
    "${CMAKE_CURRENT_SOURCE_DIR}/wallslopetest.cpp"
)

target_compile_features(WallSlopeTest PRIVATE cxx_std_20)

target_include_directories(WallSlopeTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(WallSlopeTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME wallslope COMMAND WallSlopeTest)
