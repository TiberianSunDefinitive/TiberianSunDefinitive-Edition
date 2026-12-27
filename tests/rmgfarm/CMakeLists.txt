add_executable(RMGFarmTest
    "${CMAKE_CURRENT_SOURCE_DIR}/rmgfarmtest.cpp"
)

target_compile_features(RMGFarmTest PRIVATE cxx_std_20)

target_include_directories(RMGFarmTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RMGFarmTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rmgfarm COMMAND RMGFarmTest)
