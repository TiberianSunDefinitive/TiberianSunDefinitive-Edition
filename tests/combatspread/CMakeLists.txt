add_executable(CombatSpreadTest
    "${CMAKE_CURRENT_SOURCE_DIR}/combatspreadtest.cpp"
)

target_compile_features(CombatSpreadTest PRIVATE cxx_std_20)

target_include_directories(CombatSpreadTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(CombatSpreadTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME combatspread COMMAND CombatSpreadTest)
