add_executable(DiscordSocialTest
    "${CMAKE_CURRENT_SOURCE_DIR}/discordsocialtest.cpp"
    "${CMAKE_SOURCE_DIR}/code/discordjoin.cpp"
    "${CMAKE_SOURCE_DIR}/code/discordprivate.cpp"
    "${CMAKE_SOURCE_DIR}/code/cncnetinvite.cpp"
    "${CMAKE_SOURCE_DIR}/code/p2pinvite.cpp"
    "${CMAKE_SOURCE_DIR}/code/p2pseal.cpp"
)
target_link_libraries(DiscordSocialTest PRIVATE monocypher)

target_compile_features(DiscordSocialTest PRIVATE cxx_std_20)

target_include_directories(DiscordSocialTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(DiscordSocialTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME discordsocial COMMAND DiscordSocialTest)
