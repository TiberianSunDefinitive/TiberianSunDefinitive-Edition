add_executable(StructLightRulesTest
    "${CMAKE_CURRENT_SOURCE_DIR}/structlightrules_test.cpp"
)

target_compile_features(StructLightRulesTest PRIVATE cxx_std_20)

target_include_directories(StructLightRulesTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(StructLightRulesTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME structlightrules COMMAND StructLightRulesTest)
