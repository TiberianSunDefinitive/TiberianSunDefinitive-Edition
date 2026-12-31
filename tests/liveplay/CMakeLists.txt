add_executable(LivePlayTests liveplaytests.cpp)
target_compile_features(LivePlayTests PRIVATE cxx_std_20)
target_include_directories(LivePlayTests PRIVATE "${CMAKE_SOURCE_DIR}/code")
target_compile_definitions(LivePlayTests PRIVATE NOMINMAX)
target_compile_options(LivePlayTests PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)
set_target_properties(LivePlayTests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
add_test(NAME liveplay COMMAND LivePlayTests)
