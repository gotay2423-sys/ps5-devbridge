add_executable(crash_test
    crash_test.c
)

target_link_libraries(crash_test PRIVATE devbridge)
