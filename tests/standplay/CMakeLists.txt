add_executable(StandPlayTest
    "${CMAKE_CURRENT_SOURCE_DIR}/standplaytest.cpp"
)

target_compile_features(StandPlayTest PRIVATE cxx_std_20)

target_include_directories(StandPlayTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(StandPlayTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME standplay COMMAND StandPlayTest)
