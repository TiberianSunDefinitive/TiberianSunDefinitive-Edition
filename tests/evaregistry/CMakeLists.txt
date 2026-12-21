add_executable(EvaRegistryTest
    "${CMAKE_CURRENT_SOURCE_DIR}/evaregistrytest.cpp"
)

target_compile_features(EvaRegistryTest PRIVATE cxx_std_20)

target_include_directories(EvaRegistryTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(EvaRegistryTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME evaregistry COMMAND EvaRegistryTest)
