add_executable(TrainHealTest
    "${CMAKE_CURRENT_SOURCE_DIR}/trainhealtest.cpp"
)

target_compile_features(TrainHealTest PRIVATE cxx_std_20)

target_include_directories(TrainHealTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(TrainHealTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME trainheal COMMAND TrainHealTest)
