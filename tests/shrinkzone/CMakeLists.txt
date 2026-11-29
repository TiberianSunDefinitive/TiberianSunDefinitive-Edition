add_executable(ShrinkZoneTest
    "${CMAKE_CURRENT_SOURCE_DIR}/shrinkzonetest.cpp"
)

target_compile_features(ShrinkZoneTest PRIVATE cxx_std_20)

target_include_directories(ShrinkZoneTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(ShrinkZoneTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME shrinkzone COMMAND ShrinkZoneTest)
