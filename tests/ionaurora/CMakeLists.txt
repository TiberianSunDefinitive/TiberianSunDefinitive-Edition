add_executable(IonAuroraTest
    "${CMAKE_CURRENT_SOURCE_DIR}/ionaurora_test.cpp"
)

target_compile_features(IonAuroraTest PRIVATE cxx_std_20)

target_include_directories(IonAuroraTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(IonAuroraTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME ionaurora COMMAND IonAuroraTest)
