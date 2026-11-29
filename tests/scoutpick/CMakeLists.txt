add_executable(ScoutPickTest
    "${CMAKE_CURRENT_SOURCE_DIR}/scoutpicktest.cpp"
)

target_compile_features(ScoutPickTest PRIVATE cxx_std_20)

target_include_directories(ScoutPickTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(ScoutPickTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME scoutpick COMMAND ScoutPickTest)
