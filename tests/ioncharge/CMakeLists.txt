add_executable(IonChargeTest
    "${CMAKE_CURRENT_SOURCE_DIR}/ioncharge_test.cpp"
)

target_compile_features(IonChargeTest PRIVATE cxx_std_20)

target_include_directories(IonChargeTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(IonChargeTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME ioncharge COMMAND IonChargeTest)
