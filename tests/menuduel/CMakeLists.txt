add_executable(MenuDuelTest
    "${CMAKE_CURRENT_SOURCE_DIR}/menudueltest.cpp"
)

target_compile_features(MenuDuelTest PRIVATE cxx_std_20)

target_include_directories(MenuDuelTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(MenuDuelTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME menuduel COMMAND MenuDuelTest)
