add_executable(CampaignLoadSideTest
    "${CMAKE_CURRENT_SOURCE_DIR}/campaignloadside_test.cpp"
)

target_compile_features(CampaignLoadSideTest PRIVATE cxx_std_20)

target_include_directories(CampaignLoadSideTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(CampaignLoadSideTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME campaignloadside COMMAND CampaignLoadSideTest)
