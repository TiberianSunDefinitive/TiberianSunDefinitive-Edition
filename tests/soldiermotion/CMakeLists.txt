add_executable(SoldierMotionTest
    "${CMAKE_CURRENT_SOURCE_DIR}/soldiermotiontest.cpp"
)

target_compile_features(SoldierMotionTest PRIVATE cxx_std_20)

target_include_directories(SoldierMotionTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(SoldierMotionTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME soldiermotion COMMAND SoldierMotionTest)
