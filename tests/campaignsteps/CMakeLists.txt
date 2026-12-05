# The campaign order is plain C++ and is compiled straight into the harness. It lives outside
# code/ so that the recursive glob building OpenTS cannot pick this target's entry point up.
add_executable(CampaignSteps
    "${CMAKE_CURRENT_SOURCE_DIR}/campaignstepstest.cpp"
    "${CMAKE_SOURCE_DIR}/code/campaignsteps.cpp"
)

target_compile_features(CampaignSteps PRIVATE cxx_std_20)

target_include_directories(CampaignSteps PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(CampaignSteps PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME campaignsteps COMMAND CampaignSteps)
