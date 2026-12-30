add_executable(va_tests
    main.cpp midi_tests.cpp score_tests.cpp automation_tests.cpp project_tests.cpp audio_tests.cpp session_tests.cpp device_tests.cpp transport_tests.cpp piano_tests.cpp notation_tests.cpp)
target_link_libraries(va_tests PRIVATE va_core va_options)
target_compile_definitions(va_tests PRIVATE VA_PIANO_FOLDER="${CMAKE_SOURCE_DIR}/resources/piano" VA_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data" VA_DEMO="${CMAKE_SOURCE_DIR}/resources/demo/evening_waltz.mid")
add_test(NAME va_tests COMMAND va_tests)
