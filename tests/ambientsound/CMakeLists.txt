add_executable(AmbientSoundTest
    "${CMAKE_CURRENT_SOURCE_DIR}/ambientsoundtest.cpp"
)

target_compile_features(AmbientSoundTest PRIVATE cxx_std_20)

target_include_directories(AmbientSoundTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(AmbientSoundTest PRIVATE WIN32 _WINDOWS _MBCS NOMINMAX)

target_compile_options(AmbientSoundTest PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

set_target_properties(AmbientSoundTest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME ambientsound COMMAND AmbientSoundTest)
