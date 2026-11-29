add_executable(DiscordJoinTest
    "${CMAKE_CURRENT_SOURCE_DIR}/discordjointest.cpp"
    "${CMAKE_SOURCE_DIR}/code/discordjoin.cpp"
)

target_compile_features(DiscordJoinTest PRIVATE cxx_std_20)

target_include_directories(DiscordJoinTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(DiscordJoinTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME discordjoin COMMAND DiscordJoinTest)
