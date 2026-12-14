# The tour theatre and voice-line rules (wdttour.h) are header-only and have no engine dependencies, so the
# harness compiles alone. The entry point stays here so the recursive glob building OpenTS
# cannot pick it up.
add_executable(WdtTour
    "${CMAKE_CURRENT_SOURCE_DIR}/wdttourtest.cpp"
)

target_compile_features(WdtTour PRIVATE cxx_std_20)

target_include_directories(WdtTour PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(WdtTour PRIVATE WIN32 _WINDOWS _MBCS NOMINMAX)

target_compile_options(WdtTour PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

target_link_libraries(WdtTour PRIVATE kernel32 user32 shell32)

set_target_properties(WdtTour PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME wdttour COMMAND WdtTour)
