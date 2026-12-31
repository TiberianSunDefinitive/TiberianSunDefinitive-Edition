add_executable(ObserverCompareTest observercomparetest.cpp)
target_compile_features(ObserverCompareTest PRIVATE cxx_std_20)
target_include_directories(ObserverCompareTest PRIVATE "${CMAKE_SOURCE_DIR}/code")
set_target_properties(ObserverCompareTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)
add_test(NAME observercompare COMMAND ObserverCompareTest)
