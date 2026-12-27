# The map rules and the LCW block classes are compiled straight into the harness.
add_executable(MapRulesTest
    "${CMAKE_CURRENT_SOURCE_DIR}/maprulestest.cpp"
    "${CMAKE_SOURCE_DIR}/code/buff.cpp"
    "${CMAKE_SOURCE_DIR}/code/lcw.cpp"
    "${CMAKE_SOURCE_DIR}/code/lcwstraw.cpp"
    "${CMAKE_SOURCE_DIR}/code/straw.cpp"
    "${CMAKE_SOURCE_DIR}/code/xstraw.cpp"
)

target_compile_features(MapRulesTest PRIVATE cxx_std_20)

target_include_directories(MapRulesTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(MapRulesTest PRIVATE WIN32 _WINDOWS _MBCS NOMINMAX)

target_link_libraries(MapRulesTest PRIVATE kernel32 user32 shell32)

set_target_properties(MapRulesTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME maprules COMMAND MapRulesTest)
