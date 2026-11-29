# Ion storm radio interference DSP contract test
add_executable(IonRadio
    "${CMAKE_CURRENT_SOURCE_DIR}/ionradiotest.cpp"
    "${CMAKE_SOURCE_DIR}/code/ionradio.cpp"
)

target_compile_features(IonRadio PRIVATE cxx_std_20)

target_include_directories(IonRadio PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_options(IonRadio PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

set_target_properties(IonRadio PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME ionradio COMMAND IonRadio)
