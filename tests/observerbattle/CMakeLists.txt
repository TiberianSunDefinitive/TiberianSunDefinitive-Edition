add_executable(ObserverBattleTest observerbattletest.cpp)
target_compile_features(ObserverBattleTest PRIVATE cxx_std_20)
target_include_directories(ObserverBattleTest PRIVATE "${CMAKE_SOURCE_DIR}/code")
set_target_properties(ObserverBattleTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)
add_test(NAME observerbattle COMMAND ObserverBattleTest)
