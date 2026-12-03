cmake_minimum_required(VERSION 3.20)
project(websocket_native_tests LANGUAGES CXX)
enable_testing()
find_package(Threads REQUIRED)

add_executable(task_queue_tests task_queue_tests.cpp ../../extension/core/task_queue.cpp)
target_include_directories(task_queue_tests PRIVATE ../../extension)
target_compile_features(task_queue_tests PRIVATE cxx_std_17)
target_link_libraries(task_queue_tests PRIVATE Threads::Threads)

foreach(scenario IN ITEMS frame_limit owner_callbacks concurrent_producers pending_destruction)
    add_test(NAME ${scenario} COMMAND task_queue_tests ${scenario})
    set_tests_properties(${scenario} PROPERTIES TIMEOUT 15)
endforeach()

# The transport tests link the libraries from the Linux x86 AMBuild.
if(TRANSPORT_TEST_SDK OR HTTP_TEST_SDK)
    if(NOT TRANSPORT_TEST_SDK)
        set(TRANSPORT_TEST_SDK "${HTTP_TEST_SDK}")
    endif()
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    set(root "${CMAKE_CURRENT_SOURCE_DIR}/../..")
    set(sdk "${root}/.deps/${TRANSPORT_TEST_SDK}")
    set(build "${root}/.build/linux/${TRANSPORT_TEST_SDK}")
    add_executable(http_client_test http_client_test.cpp
        "${root}/extension/http/http_request.cpp" "${root}/extension/core/task_queue.cpp")
    add_library(transport_sdk INTERFACE)
    target_compile_features(transport_sdk INTERFACE cxx_std_17)
    target_compile_options(transport_sdk INTERFACE -m32)
    target_link_options(transport_sdk INTERFACE -m32)
    target_compile_definitions(transport_sdk INTERFACE _LINUX POSIX GNUC HAVE_STDINT_H)
    target_include_directories(transport_sdk INTERFACE "${root}/extension"
        "${root}/third_party/ixwebsocket/ixwebsocket" "${sdk}/public"
        "${sdk}/sourcepawn/include" "${sdk}/public/amtl" "${sdk}/public/amtl/amtl"
        "${sdk}/public/extensions")
    target_link_libraries(transport_sdk INTERFACE
        "${build}/ixwebsocket/ixwebsocket/linux-x86/libixwebsocket.a"
        "${build}/libz/z/linux-x86/libz.a" -l:libssl.so.3 -l:libcrypto.so.3 Threads::Threads)
    target_link_libraries(http_client_test PRIVATE transport_sdk)

    file(GLOB_RECURSE extension_sources CONFIGURE_DEPENDS "${root}/extension/*.cpp")
    add_executable(extension_native_test websocket_keyvalues.cpp native_contracts.cpp
        ${extension_sources} "${sdk}/public/smsdk_ext.cpp")
    target_link_libraries(extension_native_test PRIVATE transport_sdk)
    add_test(NAME websocket_keyvalues COMMAND extension_native_test)
    add_test(NAME websocket_native_options COMMAND extension_native_test --options)
    add_test(NAME websocket_inbound_limits COMMAND extension_native_test --limits)
    add_test(NAME websocket_send_failure COMMAND extension_native_test --send-failure)
    add_test(NAME websocket_settings COMMAND extension_native_test --settings)
    add_test(NAME websocket_callbacks COMMAND extension_native_test --callbacks)
    add_test(NAME http_native_loopback COMMAND Python3::Interpreter
        "${CMAKE_CURRENT_SOURCE_DIR}/http_loopback.py" $<TARGET_FILE:extension_native_test> --http)
    set_tests_properties(websocket_inbound_limits websocket_send_failure http_native_loopback websocket_settings websocket_callbacks websocket_keyvalues websocket_native_options PROPERTIES TIMEOUT 30)
    add_test(NAME http_loopback COMMAND Python3::Interpreter
        "${CMAKE_CURRENT_SOURCE_DIR}/http_loopback.py" $<TARGET_FILE:http_client_test>)
    set_tests_properties(http_loopback PROPERTIES TIMEOUT 45)
endif()
