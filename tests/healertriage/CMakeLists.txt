# Healer domain classification, triage scoring, preemption and escort post test
add_executable(HealerTriage
    "${CMAKE_CURRENT_SOURCE_DIR}/healertriagetest.cpp"
)

target_compile_features(HealerTriage PRIVATE cxx_std_20)

target_include_directories(HealerTriage PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_options(HealerTriage PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

set_target_properties(HealerTriage PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME healertriage COMMAND HealerTriage)
