add_executable(CampaignIntroTest
    "${CMAKE_CURRENT_SOURCE_DIR}/campaignintrotest.cpp"
)

target_compile_features(CampaignIntroTest PRIVATE cxx_std_20)

target_include_directories(CampaignIntroTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(CampaignIntroTest PRIVATE
    OPENTS_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

set_target_properties(CampaignIntroTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME campaignintro COMMAND CampaignIntroTest)
