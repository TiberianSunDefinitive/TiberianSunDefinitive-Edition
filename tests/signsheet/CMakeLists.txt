add_executable(SignSheetTest
    signsheettest.cpp
)
target_include_directories(SignSheetTest PRIVATE
    ${CMAKE_SOURCE_DIR}/code
)
set_target_properties(SignSheetTest PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
)
add_test(NAME signsheet COMMAND SignSheetTest)
