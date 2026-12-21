add_executable(CameoSortTest
    "${CMAKE_CURRENT_SOURCE_DIR}/cameosorttest.cpp"
)

target_compile_features(CameoSortTest PRIVATE cxx_std_20)

target_include_directories(CameoSortTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(CameoSortTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME cameosort COMMAND CameoSortTest)
