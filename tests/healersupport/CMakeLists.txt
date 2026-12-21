add_executable(HealerSupportTest
    "${CMAKE_CURRENT_SOURCE_DIR}/healersupport_test.cpp"
)

target_compile_features(HealerSupportTest PRIVATE cxx_std_20)

target_include_directories(HealerSupportTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(HealerSupportTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME healersupport COMMAND HealerSupportTest)
