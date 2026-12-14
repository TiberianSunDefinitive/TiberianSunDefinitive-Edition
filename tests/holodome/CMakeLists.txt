# The holotable dome geometry (holodome.h) is header-only and has no engine dependencies, so the
# harness compiles alone. The entry point stays here so the recursive glob building OpenTS
# cannot pick it up.
add_executable(HoloDomeTest
    "${CMAKE_CURRENT_SOURCE_DIR}/holodometest.cpp"
)

target_compile_features(HoloDomeTest PRIVATE cxx_std_20)

target_include_directories(HoloDomeTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(HoloDomeTest PRIVATE WIN32 _WINDOWS _MBCS NOMINMAX)

target_compile_options(HoloDomeTest PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

target_link_libraries(HoloDomeTest PRIVATE kernel32 user32 shell32)

set_target_properties(HoloDomeTest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME holodome COMMAND HoloDomeTest)
