# The row reader RLE_Blit hands depth-shape bytes through. Header only, so nothing of the engine
# is compiled in.
add_executable(DepthRowTest
    "${CMAKE_CURRENT_SOURCE_DIR}/depthrowtest.cpp"
)

target_compile_features(DepthRowTest PRIVATE cxx_std_20)

target_include_directories(DepthRowTest PRIVATE "${CMAKE_SOURCE_DIR}/code")
target_compile_definitions(DepthRowTest PRIVATE NOMINMAX)

set_target_properties(DepthRowTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME depthrow COMMAND DepthRowTest)
