add_executable(UnitActivityTest
    "${CMAKE_CURRENT_SOURCE_DIR}/unitactivitytest.cpp"
)

target_compile_features(UnitActivityTest PRIVATE cxx_std_20)

target_include_directories(UnitActivityTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(UnitActivityTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME unitactivity COMMAND UnitActivityTest)
