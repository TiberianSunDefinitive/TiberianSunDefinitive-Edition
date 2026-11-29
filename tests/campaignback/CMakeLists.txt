# The briefing back-and-forth helpers are header-only and have no engine dependencies, so the
# harness compiles alone. The entry point stays here so the recursive glob building OpenTS
# cannot pick it up.
add_executable(CampaignBack
    "${CMAKE_CURRENT_SOURCE_DIR}/campaignbacktest.cpp"
)

target_compile_features(CampaignBack PRIVATE cxx_std_20)

target_include_directories(CampaignBack PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(CampaignBack PRIVATE WIN32 _WINDOWS _MBCS NOMINMAX)

target_compile_options(CampaignBack PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

target_link_libraries(CampaignBack PRIVATE kernel32 user32 shell32)

set_target_properties(CampaignBack PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME campaignback COMMAND CampaignBack)
