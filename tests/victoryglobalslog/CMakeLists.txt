add_executable(VictoryGlobalsLogTest
    "${CMAKE_CURRENT_SOURCE_DIR}/victoryglobalslogtest.cpp"
    "${CMAKE_SOURCE_DIR}/code/victoryglobalslog.cpp"
)

target_compile_features(VictoryGlobalsLogTest PRIVATE cxx_std_20)

target_include_directories(VictoryGlobalsLogTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(VictoryGlobalsLogTest PRIVATE WIN32 _WINDOWS _MBCS NOMINMAX)

target_compile_options(VictoryGlobalsLogTest PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

set_target_properties(VictoryGlobalsLogTest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME victoryglobalslog COMMAND VictoryGlobalsLogTest)
