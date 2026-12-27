add_executable(HabitatTest
    "${CMAKE_CURRENT_SOURCE_DIR}/habitattest.cpp"
)

target_compile_features(HabitatTest PRIVATE cxx_std_20)

target_include_directories(HabitatTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(HabitatTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME habitat COMMAND HabitatTest)
