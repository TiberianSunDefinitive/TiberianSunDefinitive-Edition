# The holotable quick actions (holoquick.h) are header-only and has no engine dependencies, so the
# harness compiles alone. The entry point stays here so the recursive glob building OpenTS
# cannot pick it up.
add_executable(HoloQuickTest
    "${CMAKE_CURRENT_SOURCE_DIR}/holoquicktest.cpp"
)

target_compile_features(HoloQuickTest PRIVATE cxx_std_20)

target_include_directories(HoloQuickTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(HoloQuickTest PRIVATE WIN32 _WINDOWS _MBCS NOMINMAX)

target_compile_options(HoloQuickTest PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

target_link_libraries(HoloQuickTest PRIVATE kernel32 user32 shell32)

set_target_properties(HoloQuickTest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME holoquick COMMAND HoloQuickTest)
