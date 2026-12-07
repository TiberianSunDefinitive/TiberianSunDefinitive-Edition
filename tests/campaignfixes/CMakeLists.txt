add_executable(CampaignFixesTest
    "${CMAKE_CURRENT_SOURCE_DIR}/campaignfixestest.cpp"
)

target_compile_features(CampaignFixesTest PRIVATE cxx_std_20)

target_include_directories(CampaignFixesTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(CampaignFixesTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME campaignfixes COMMAND CampaignFixesTest)
