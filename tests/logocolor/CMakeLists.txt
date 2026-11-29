add_executable(LogoColorTest
    "${CMAKE_CURRENT_SOURCE_DIR}/logocolortest.cpp"
)

target_compile_features(LogoColorTest PRIVATE cxx_std_20)

target_include_directories(LogoColorTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(LogoColorTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME logocolor COMMAND LogoColorTest)
