add_executable(LosePromptTest
    "${CMAKE_CURRENT_SOURCE_DIR}/loseprompt_test.cpp"
)

target_compile_features(LosePromptTest PRIVATE cxx_std_20)

target_include_directories(LosePromptTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(LosePromptTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME loseprompt COMMAND LosePromptTest)
