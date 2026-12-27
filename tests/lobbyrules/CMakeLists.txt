add_executable(LobbyRulesTest
    "${CMAKE_CURRENT_SOURCE_DIR}/lobbyrulestest.cpp"
)

target_compile_features(LobbyRulesTest PRIVATE cxx_std_20)

target_include_directories(LobbyRulesTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(LobbyRulesTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME lobbyrules COMMAND LobbyRulesTest)
