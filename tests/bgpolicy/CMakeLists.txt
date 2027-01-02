add_executable(BgPolicyTest
    "${CMAKE_CURRENT_SOURCE_DIR}/bgpolicytest.cpp"
    "${CMAKE_SOURCE_DIR}/code/bgpolicy.cpp"
    "${CMAKE_SOURCE_DIR}/code/cputopo.cpp"
)

target_compile_features(BgPolicyTest PRIVATE cxx_std_20)

target_include_directories(BgPolicyTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
    "${CMAKE_CURRENT_SOURCE_DIR}"
)

target_compile_definitions(BgPolicyTest PRIVATE WIN32 _WINDOWS _MBCS NOMINMAX)

target_compile_options(BgPolicyTest PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus ${OPENTS_ARCH_SSE2} /fp:precise>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus ${OPENTS_ARCH_SSE2} /fp:precise>
)

target_link_libraries(BgPolicyTest PRIVATE kernel32)

set_target_properties(BgPolicyTest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME bgpolicy COMMAND BgPolicyTest)
