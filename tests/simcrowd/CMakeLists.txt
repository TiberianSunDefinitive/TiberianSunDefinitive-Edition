add_executable(SimCrowdTest
    "${CMAKE_CURRENT_SOURCE_DIR}/simcrowdtest.cpp"
)

target_compile_features(SimCrowdTest PRIVATE cxx_std_20)

target_include_directories(SimCrowdTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(SimCrowdTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME simcrowd COMMAND SimCrowdTest)
