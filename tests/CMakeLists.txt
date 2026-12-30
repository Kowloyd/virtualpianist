add_executable(va_tests
    main.cpp midi_tests.cpp score_tests.cpp automation_tests.cpp project_tests.cpp audio_tests.cpp session_tests.cpp device_tests.cpp transport_tests.cpp)
target_link_libraries(va_tests PRIVATE va_core va_options)
add_test(NAME va_tests COMMAND va_tests)
