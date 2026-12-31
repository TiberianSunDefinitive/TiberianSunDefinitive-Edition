cmake_minimum_required(VERSION 3.23)
project(EpicRelay LANGUAGES CXX)

if(NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "The Epic relay helper requires the x64 Visual Studio toolchain.")
endif()

set(EOS_SDK_ROOT "" CACHE PATH "External EOS C SDK folder containing Include, Lib and Bin")
set(eos_library "EOSSDK-Win64-Shipping")
foreach(item IN ITEMS "Include/eos_sdk.h" "Lib/${eos_library}.lib" "Bin/${eos_library}.dll")
    if(NOT EXISTS "${EOS_SDK_ROOT}/${item}")
        message(FATAL_ERROR "Set EOS_SDK_ROOT to a local SDK containing ${item}.")
    endif()
endforeach()

enable_testing()
function(add_epic_helper name service)
    add_executable(${name} main.cpp device.cpp ${service}.cpp ${ARGN})
    target_compile_definitions(${name} PRIVATE EOS_SDK_BIN=L"${EOS_SDK_ROOT}/Bin")
    target_link_libraries(${name} PRIVATE "${EOS_SDK_ROOT}/Lib/${eos_library}.lib" delayimp)
    target_link_options(${name} PRIVATE "/DELAYLOAD:${eos_library}.dll")

    # Exercise the production callbacks against a local double without loading the SDK.
    add_executable(${name}test ${service}test.cpp device.cpp ${service}.cpp ${ARGN})
    target_compile_definitions(${name}test PRIVATE EOS_MONOLITHIC=1)
    add_test(NAME ${name}.offline COMMAND ${name}test)
    add_test(NAME ${name}.unconfigured COMMAND ${name})
    set_tests_properties(${name}.unconfigured PROPERTIES
        ENVIRONMENT "OPENTS_EOS_PRODUCT_ID="
        PASS_REGULAR_EXPRESSION "^ERROR CONFIG")

    foreach(target IN ITEMS ${name} ${name}test)
        target_include_directories(${target} SYSTEM PRIVATE "${EOS_SDK_ROOT}/Include")
        target_compile_features(${target} PRIVATE cxx_std_20)
        target_compile_options(${target} PRIVATE /W4 /EHsc /Zc:__cplusplus)
    endforeach()
endfunction()

# Services that share a helper have offline tests of their own.
function(add_epic_test name)
    add_executable(${name}test ${ARGN})
    target_compile_definitions(${name}test PRIVATE EOS_MONOLITHIC=1)
    target_include_directories(${name}test SYSTEM PRIVATE "${EOS_SDK_ROOT}/Include")
    target_compile_features(${name}test PRIVATE cxx_std_20)
    target_compile_options(${name}test PRIVATE /W4 /EHsc /Zc:__cplusplus)
    add_test(NAME ${name}.offline COMMAND ${name}test)
endfunction()

add_epic_helper(epicrelay relay account.cpp bridge.cpp)
target_sources(epicrelay PRIVATE lobby.cpp friendlist.cpp)
target_link_libraries(epicrelay PRIVATE ws2_32 winmm)
target_link_libraries(epicrelaytest PRIVATE ws2_32)
add_epic_test(epicrelaylobby lobbytest.cpp device.cpp friendlist.cpp lobby.cpp)

# Stands in for Epic's library under the real relay helper, for matches between two games on one PC (docs/NETWORK_SOAK.md).
add_library(epicsim SHARED simulator/epicsim.cpp)
target_compile_definitions(epicsim PRIVATE EOS_BUILD_DLL=1)
target_include_directories(epicsim SYSTEM PRIVATE "${EOS_SDK_ROOT}/Include")
target_compile_features(epicsim PRIVATE cxx_std_20)
target_compile_options(epicsim PRIVATE /W4 /EHsc /Zc:__cplusplus)
target_link_libraries(epicsim PRIVATE ws2_32 user32)
set_target_properties(epicsim PROPERTIES OUTPUT_NAME ${eos_library}
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/simulator"
    ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/simulator")
add_epic_helper(epicprofile cloud account.cpp)
target_sources(epicprofile PRIVATE friends.cpp friendlist.cpp)
target_compile_definitions(epicprofile PRIVATE OPENTS_PROFILE_HELPER=1)
target_link_libraries(epicprofile PRIVATE shell32 ole32 cabinet bcrypt)
target_link_libraries(epicprofiletest PRIVATE cabinet)

add_epic_test(epicfriends friendstest.cpp device.cpp account.cpp friends.cpp friendlist.cpp)

add_test(NAME epicprofile.invalidkey COMMAND epicprofile)
set_tests_properties(epicprofile.invalidkey PROPERTIES
    ENVIRONMENT "OPENTS_EOS_PRODUCT_ID=fixture;OPENTS_EOS_SANDBOX_ID=fixture;OPENTS_EOS_DEPLOYMENT_ID=fixture;OPENTS_EOS_CLIENT_ID=fixture;OPENTS_EOS_CLIENT_SECRET=fixture;OPENTS_EOS_ENCRYPTION_KEY=invalid"
    PASS_REGULAR_EXPRESSION "^ERROR CONFIG")
