
add_executable(Spotlight
    "${CMAKE_CURRENT_SOURCE_DIR}/spotlighttest.cpp"
)

target_compile_features(Spotlight PRIVATE cxx_std_20)

target_include_directories(Spotlight PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(Spotlight PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME spotlight COMMAND Spotlight)
