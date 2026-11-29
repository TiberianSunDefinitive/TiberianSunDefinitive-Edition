add_executable(TibAvoidTest
    "${CMAKE_CURRENT_SOURCE_DIR}/tibavoidtest.cpp"
)

target_compile_features(TibAvoidTest PRIVATE cxx_std_20)

target_include_directories(TibAvoidTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(TibAvoidTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME tibavoid COMMAND TibAvoidTest)
