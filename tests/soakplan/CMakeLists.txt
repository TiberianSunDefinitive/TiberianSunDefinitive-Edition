# The injector schedule is header-only.
add_executable(SoakPlanContract
    "${CMAKE_CURRENT_SOURCE_DIR}/soakplancontract.cpp"
)

target_compile_features(SoakPlanContract PRIVATE cxx_std_20)

target_include_directories(SoakPlanContract PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_options(SoakPlanContract PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

set_target_properties(SoakPlanContract PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME soakplan COMMAND SoakPlanContract)
