add_executable(WalkerWreckTest
    "${CMAKE_CURRENT_SOURCE_DIR}/walkerwrecktest.cpp"
)

target_compile_features(WalkerWreckTest PRIVATE cxx_std_20)

target_include_directories(WalkerWreckTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(WalkerWreckTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME walkerwreck COMMAND WalkerWreckTest)
