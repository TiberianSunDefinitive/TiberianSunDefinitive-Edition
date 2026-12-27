add_executable(RmgRoad
    "${CMAKE_CURRENT_SOURCE_DIR}/rmgroadtest.cpp"
)

target_compile_features(RmgRoad PRIVATE cxx_std_20)

target_include_directories(RmgRoad PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RmgRoad PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rmgroad COMMAND RmgRoad)
