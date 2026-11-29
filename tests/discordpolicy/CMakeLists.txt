add_executable(DiscordPolicyTest
    "${CMAKE_CURRENT_SOURCE_DIR}/discordpolicytest.cpp"
)

target_compile_features(DiscordPolicyTest PRIVATE cxx_std_20)

target_include_directories(DiscordPolicyTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(DiscordPolicyTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME discordpolicy COMMAND DiscordPolicyTest)
