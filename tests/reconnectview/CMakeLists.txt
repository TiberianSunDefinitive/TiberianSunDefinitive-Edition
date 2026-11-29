# The waiting-screen view model is header-only.
add_executable(ReconnectViewContract
    "${CMAKE_CURRENT_SOURCE_DIR}/reconnectviewcontract.cpp"
)

target_compile_features(ReconnectViewContract PRIVATE cxx_std_20)

target_include_directories(ReconnectViewContract PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_options(ReconnectViewContract PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

set_target_properties(ReconnectViewContract PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME reconnectview COMMAND ReconnectViewContract)
