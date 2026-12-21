add_executable(LangRulesLoadTest
    "${CMAKE_CURRENT_SOURCE_DIR}/langrulesload_test.cpp"
)

target_compile_features(LangRulesLoadTest PRIVATE cxx_std_20)

target_include_directories(LangRulesLoadTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(LangRulesLoadTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME langrulesload COMMAND LangRulesLoadTest)
