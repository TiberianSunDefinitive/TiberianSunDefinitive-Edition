add_executable(LangOverrideTest
    "${CMAKE_CURRENT_SOURCE_DIR}/langoverridetest.cpp"
)

target_compile_features(LangOverrideTest PRIVATE cxx_std_20)

target_include_directories(LangOverrideTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(LangOverrideTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME langoverride COMMAND LangOverrideTest)
