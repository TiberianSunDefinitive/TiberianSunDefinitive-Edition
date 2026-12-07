add_executable(CarryallPickupTest
    "${CMAKE_CURRENT_SOURCE_DIR}/carryallpickuptest.cpp"
)

target_compile_features(CarryallPickupTest PRIVATE cxx_std_20)

target_include_directories(CarryallPickupTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(CarryallPickupTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME carryallpickup COMMAND CarryallPickupTest)
