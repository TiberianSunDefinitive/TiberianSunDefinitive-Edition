add_executable(SpriteReplaceTest
    "${CMAKE_CURRENT_SOURCE_DIR}/sprite_replace_test.cpp"
)

target_compile_features(SpriteReplaceTest PRIVATE cxx_std_20)

target_include_directories(SpriteReplaceTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(SpriteReplaceTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME sprite_replace COMMAND SpriteReplaceTest)
