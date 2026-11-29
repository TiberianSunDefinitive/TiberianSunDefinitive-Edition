add_executable(AudioTickTest
    "${CMAKE_CURRENT_SOURCE_DIR}/audioticktest.cpp"
)

target_compile_features(AudioTickTest PRIVATE cxx_std_20)

target_include_directories(AudioTickTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(AudioTickTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME audiotick COMMAND AudioTickTest)
