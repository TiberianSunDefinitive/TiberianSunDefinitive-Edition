add_executable(HotkeyHelpTest
    "${CMAKE_CURRENT_SOURCE_DIR}/hotkeyhelptest.cpp"
    "${CMAKE_SOURCE_DIR}/code/hotkeyhelp.cpp"
)

target_compile_features(HotkeyHelpTest PRIVATE cxx_std_20)

target_include_directories(HotkeyHelpTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(HotkeyHelpTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME hotkeyhelp COMMAND HotkeyHelpTest)
