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
