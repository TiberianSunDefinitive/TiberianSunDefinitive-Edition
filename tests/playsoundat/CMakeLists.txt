add_executable(PlaySoundAtTest
    "${CMAKE_CURRENT_SOURCE_DIR}/playsoundattest.cpp"
)

target_compile_features(PlaySoundAtTest PRIVATE cxx_std_20)

target_include_directories(PlaySoundAtTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(PlaySoundAtTest PRIVATE WIN32 _WINDOWS _MBCS NOMINMAX)

target_compile_options(PlaySoundAtTest PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

set_target_properties(PlaySoundAtTest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME playsoundat COMMAND PlaySoundAtTest)
