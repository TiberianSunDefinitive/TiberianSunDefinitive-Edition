add_executable(SignInterferenceTest
    signinterferencetest.cpp
)
target_include_directories(SignInterferenceTest PRIVATE
    ${CMAKE_SOURCE_DIR}/code
)
set_target_properties(SignInterferenceTest PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
)
add_test(NAME signinterference COMMAND SignInterferenceTest)
