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

# The HTTP tests use the transport libraries from the Linux x86 AMBuild.
if(HTTP_TEST_SDK)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    set(root "${CMAKE_CURRENT_SOURCE_DIR}/../..")
    set(sdk "${root}/.deps/${HTTP_TEST_SDK}")
    set(build "${root}/.build/linux/${HTTP_TEST_SDK}")
    add_executable(http_client_test http_client_test.cpp
        "${root}/extension/http/http_request.cpp" "${root}/extension/core/task_queue.cpp")
    target_compile_features(http_client_test PRIVATE cxx_std_17)
    target_compile_options(http_client_test PRIVATE -m32)
    target_link_options(http_client_test PRIVATE -m32)
    target_compile_definitions(http_client_test PRIVATE _LINUX POSIX GNUC HAVE_STDINT_H)
    target_include_directories(http_client_test PRIVATE "${root}/extension"
        "${root}/third_party/ixwebsocket/ixwebsocket" "${sdk}/public"
        "${sdk}/sourcepawn/include" "${sdk}/public/amtl" "${sdk}/public/amtl/amtl"
        "${sdk}/public/extensions")
    target_link_libraries(http_client_test PRIVATE
        "${build}/ixwebsocket/ixwebsocket/linux-x86/libixwebsocket.a"
        "${build}/libz/z/linux-x86/libz.a" -l:libssl.so.3 -l:libcrypto.so.3 Threads::Threads)
    add_test(NAME http_loopback COMMAND Python3::Interpreter
        "${CMAKE_CURRENT_SOURCE_DIR}/http_loopback.py" $<TARGET_FILE:http_client_test>)
    set_tests_properties(http_loopback PROPERTIES TIMEOUT 45)
endif()
