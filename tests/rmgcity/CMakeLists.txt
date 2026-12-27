add_executable(RMGCityTest
    "${CMAKE_CURRENT_SOURCE_DIR}/rmgcitytest.cpp"
)

target_compile_features(RMGCityTest PRIVATE cxx_std_20)

target_include_directories(RMGCityTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RMGCityTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rmgcity COMMAND RMGCityTest)
