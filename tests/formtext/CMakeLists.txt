add_executable(FormTextTests
    formtexttest.cpp
    "${CMAKE_SOURCE_DIR}/code/formtext.cpp"
)
target_compile_features(FormTextTests PRIVATE cxx_std_20)
target_include_directories(FormTextTests PRIVATE "${CMAKE_SOURCE_DIR}/code")
target_compile_definitions(FormTextTests PRIVATE NOMINMAX)
target_compile_options(FormTextTests PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)
set_target_properties(FormTextTests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
add_test(NAME formtext COMMAND FormTextTests)
