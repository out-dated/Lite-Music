# Lite-Music tests. Each test is a small standalone executable that returns
# 0 on success and prints one line per failed check.
set(LITEMUSIC_TESTS
    test_core
    test_json
    test_http
    test_innertube
    test_stream
    test_player
    test_dsp
    test_suggest
)

foreach(test_name IN LISTS LITEMUSIC_TESTS)
    add_executable(${test_name} ${test_name}.c)
    target_link_libraries(${test_name} PRIVATE litemusic_net)
    target_compile_options(${test_name} PRIVATE -Wall -Wextra -Wpedantic)
    add_test(NAME ${test_name} COMMAND ${test_name})
endforeach()

target_compile_definitions(test_innertube PRIVATE
    LM_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
target_compile_definitions(test_stream PRIVATE
    LM_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

target_link_libraries(test_player PRIVATE litemusic_audio litemusic_player)
