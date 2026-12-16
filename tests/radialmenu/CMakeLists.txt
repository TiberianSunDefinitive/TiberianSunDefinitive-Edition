add_executable(RadialMenu
    "${CMAKE_CURRENT_SOURCE_DIR}/radialmenutest.cpp"
)

target_compile_features(RadialMenu PRIVATE cxx_std_20)

target_include_directories(RadialMenu PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RadialMenu PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME radialmenu COMMAND RadialMenu)
