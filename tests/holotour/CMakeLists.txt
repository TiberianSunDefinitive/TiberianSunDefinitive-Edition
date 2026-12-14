# The holotable tour colours and battle log (holotour.h) is header-only and has no engine dependencies, so the
# harness compiles alone. The entry point stays here so the recursive glob building OpenTS
# cannot pick it up.
add_executable(HoloTourTest
    "${CMAKE_CURRENT_SOURCE_DIR}/holotourtest.cpp"
)

target_compile_features(HoloTourTest PRIVATE cxx_std_20)

target_include_directories(HoloTourTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(HoloTourTest PRIVATE WIN32 _WINDOWS _MBCS NOMINMAX)

target_compile_options(HoloTourTest PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

target_link_libraries(HoloTourTest PRIVATE kernel32 user32 shell32)

set_target_properties(HoloTourTest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME holotour COMMAND HoloTourTest)
