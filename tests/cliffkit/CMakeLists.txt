add_executable(CliffKitTest
    "${CMAKE_CURRENT_SOURCE_DIR}/cliffkittest.cpp"
)

target_compile_features(CliffKitTest PRIVATE cxx_std_20)

target_include_directories(CliffKitTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(CliffKitTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME cliffkit COMMAND CliffKitTest)
