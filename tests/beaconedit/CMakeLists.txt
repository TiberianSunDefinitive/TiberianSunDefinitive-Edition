add_executable(BeaconEditContract
    "${CMAKE_CURRENT_SOURCE_DIR}/beaconeditcontract.cpp"
)

target_compile_features(BeaconEditContract PRIVATE cxx_std_20)

target_include_directories(BeaconEditContract PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(BeaconEditContract PRIVATE
    WIN32 _WINDOWS _MBCS NOMINMAX
    SOURCE_ROOT="${CMAKE_SOURCE_DIR}"
)

target_compile_options(BeaconEditContract PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

set_target_properties(BeaconEditContract PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME beaconedit COMMAND BeaconEditContract)
