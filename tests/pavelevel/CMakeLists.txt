add_executable(PaveLevelTest
    "${CMAKE_CURRENT_SOURCE_DIR}/pavelevelcontract.cpp"
)

target_compile_features(PaveLevelTest PRIVATE cxx_std_20)

target_include_directories(PaveLevelTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(PaveLevelTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME pavelevel COMMAND PaveLevelTest)
