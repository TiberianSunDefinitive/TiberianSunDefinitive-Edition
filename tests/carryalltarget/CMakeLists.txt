add_executable(CarryallTargetTest
    "${CMAKE_CURRENT_SOURCE_DIR}/carryalltargettest.cpp"
)

target_compile_features(CarryallTargetTest PRIVATE cxx_std_20)

target_include_directories(CarryallTargetTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(CarryallTargetTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME carryalltarget COMMAND CarryallTargetTest)
