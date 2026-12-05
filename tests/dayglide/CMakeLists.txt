add_executable(DayGlideTest
    "${CMAKE_CURRENT_SOURCE_DIR}/dayglidetest.cpp"
)

target_compile_features(DayGlideTest PRIVATE cxx_std_20)

target_include_directories(DayGlideTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(DayGlideTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME dayglide COMMAND DayGlideTest)
