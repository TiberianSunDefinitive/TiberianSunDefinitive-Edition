add_executable(TokyoVehLightTest
    "${CMAKE_CURRENT_SOURCE_DIR}/tokyovehlighttest.cpp"
)

target_compile_features(TokyoVehLightTest PRIVATE cxx_std_20)

target_include_directories(TokyoVehLightTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(TokyoVehLightTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME tokyovehlight COMMAND TokyoVehLightTest)
