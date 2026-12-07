add_executable(SpyDisguiseTest
    "${CMAKE_CURRENT_SOURCE_DIR}/spydisguisetest.cpp"
)

target_compile_features(SpyDisguiseTest PRIVATE cxx_std_20)

target_compile_definitions(SpyDisguiseTest PRIVATE SPYDISGUISE_PURE_ONLY)

target_include_directories(SpyDisguiseTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(SpyDisguiseTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME spydisguise COMMAND SpyDisguiseTest)
