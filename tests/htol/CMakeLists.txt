add_executable(HtolTest
    "${CMAKE_CURRENT_SOURCE_DIR}/htoltest.cpp"
)

target_compile_features(HtolTest PRIVATE cxx_std_20)

target_compile_definitions(HtolTest PRIVATE HTOL_PURE_ONLY)

target_include_directories(HtolTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(HtolTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME htol COMMAND HtolTest)
