# The holotable W3N bar (holonews.h) is header-only and has no engine dependencies, so the
# harness compiles alone. The entry point stays here so the recursive glob building OpenTS
# cannot pick it up.
add_executable(HoloNewsTest
    "${CMAKE_CURRENT_SOURCE_DIR}/holonewstest.cpp"
)

target_compile_features(HoloNewsTest PRIVATE cxx_std_20)

target_include_directories(HoloNewsTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(HoloNewsTest PRIVATE WIN32 _WINDOWS _MBCS NOMINMAX)

target_compile_options(HoloNewsTest PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

target_link_libraries(HoloNewsTest PRIVATE kernel32 user32 shell32)

set_target_properties(HoloNewsTest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME holonews COMMAND HoloNewsTest)
