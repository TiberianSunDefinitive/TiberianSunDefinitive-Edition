add_executable(TrigSoundActionsTest
    "${CMAKE_CURRENT_SOURCE_DIR}/trigsoundactionstest.cpp"
)

target_compile_features(TrigSoundActionsTest PRIVATE cxx_std_20)

target_include_directories(TrigSoundActionsTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(TrigSoundActionsTest PRIVATE WIN32 _WINDOWS _MBCS NOMINMAX)

target_compile_options(TrigSoundActionsTest PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

set_target_properties(TrigSoundActionsTest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME trigsoundactions COMMAND TrigSoundActionsTest)
