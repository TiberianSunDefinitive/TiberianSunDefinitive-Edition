# The bundle framing is header-only; admission is compiled in.
add_executable(NetBundleContract
    "${CMAKE_CURRENT_SOURCE_DIR}/netbundlecontract.cpp"
    "${CMAKE_SOURCE_DIR}/code/netadmit.cpp"
)

target_compile_features(NetBundleContract PRIVATE cxx_std_20)

target_include_directories(NetBundleContract PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_options(NetBundleContract PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

set_target_properties(NetBundleContract PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME netbundle COMMAND NetBundleContract)
