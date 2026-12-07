add_executable(HtolDemoTest
    "${CMAKE_CURRENT_SOURCE_DIR}/htoldemotest.cpp"
)

target_compile_features(HtolDemoTest PRIVATE cxx_std_20)

target_include_directories(HtolDemoTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(HtolDemoTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME htoldemo COMMAND HtolDemoTest)
