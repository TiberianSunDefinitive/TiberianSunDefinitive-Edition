add_executable(MenuThemeTest
    "${CMAKE_CURRENT_SOURCE_DIR}/menuthemetest.cpp"
)

target_compile_features(MenuThemeTest PRIVATE cxx_std_20)

target_include_directories(MenuThemeTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(MenuThemeTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME menutheme COMMAND MenuThemeTest)
