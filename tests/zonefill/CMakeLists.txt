add_executable(ZoneFillTest
    "${CMAKE_CURRENT_SOURCE_DIR}/zonefilltest.cpp"
)

target_compile_features(ZoneFillTest PRIVATE cxx_std_20)

target_include_directories(ZoneFillTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(ZoneFillTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME zonefill COMMAND ZoneFillTest)
