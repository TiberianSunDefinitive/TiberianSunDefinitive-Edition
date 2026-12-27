add_executable(MapTrialTest
    "${CMAKE_CURRENT_SOURCE_DIR}/maptrialtest.cpp"
    "${CMAKE_SOURCE_DIR}/code/maptrial.cpp"
)

target_compile_features(MapTrialTest PRIVATE cxx_std_20)

target_include_directories(MapTrialTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(MapTrialTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME maptrial COMMAND MapTrialTest)
