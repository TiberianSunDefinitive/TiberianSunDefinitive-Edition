add_executable(AISeatTest
    "${CMAKE_CURRENT_SOURCE_DIR}/aiseattest.cpp"
)

target_compile_features(AISeatTest PRIVATE cxx_std_20)

target_include_directories(AISeatTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(AISeatTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME aiseat COMMAND AISeatTest)
