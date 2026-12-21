add_executable(OpportunityFireTest
    "${CMAKE_CURRENT_SOURCE_DIR}/opportunityfiretest.cpp"
)

target_compile_features(OpportunityFireTest PRIVATE cxx_std_20)

target_include_directories(OpportunityFireTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(OpportunityFireTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME opportunityfire COMMAND OpportunityFireTest)
