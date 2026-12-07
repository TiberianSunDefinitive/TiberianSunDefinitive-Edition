add_executable(ColorDropdownTest
    "${CMAKE_CURRENT_SOURCE_DIR}/colordropdowntest.cpp"
)

target_compile_features(ColorDropdownTest PRIVATE cxx_std_20)

target_compile_definitions(ColorDropdownTest PRIVATE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
)

target_include_directories(ColorDropdownTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(ColorDropdownTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME colordropdown COMMAND ColorDropdownTest)
