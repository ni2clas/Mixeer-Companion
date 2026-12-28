function(mixeer_test name)
    qt_add_executable(${name} ${name}.cpp ${ARGN})
    target_link_libraries(${name} PRIVATE mixeer_protocol Qt6::Test)
    add_test(NAME ${name} COMMAND ${name})
endfunction()

mixeer_test(tst_framing)
mixeer_test(tst_messages)
mixeer_test(tst_device fake_transport.hpp)
mixeer_test(tst_sync fake_transport.hpp fake_audio_backend.hpp)
target_link_libraries(tst_sync PRIVATE mixeer_sync)

# End to end against the firmware's native64 simulator; skipped when it is
# missing. Build it in the firmware repository:
#   make -C firmware BOARD=native64 all
set(MIXEER_SIM_ELF "${CMAKE_SOURCE_DIR}/../Mixeer/firmware/bin/native64/mixeer.elf"
    CACHE FILEPATH "native64 build of the Mixeer firmware")
mixeer_test(tst_simulator)
target_compile_definitions(tst_simulator PRIVATE MIXEER_SIM_ELF="${MIXEER_SIM_ELF}")
set_tests_properties(tst_simulator PROPERTIES TIMEOUT 90)

# PulseBackend against a private PulseAudio daemon the test starts itself;
# skipped when `pulseaudio` / `pactl` are missing.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    mixeer_test(tst_pulse pulse_test_server.hpp)
    target_link_libraries(tst_pulse PRIVATE mixeer_audio)
    set_tests_properties(tst_pulse PROPERTIES TIMEOUT 60)
endif()

# End to end: simulator + private PulseAudio daemon + sync engine.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    mixeer_test(tst_sync_e2e pulse_test_server.hpp)
    target_link_libraries(tst_sync_e2e PRIVATE mixeer_sync)
    target_compile_definitions(tst_sync_e2e PRIVATE MIXEER_SIM_ELF="${MIXEER_SIM_ELF}")
    set_tests_properties(tst_sync_e2e PROPERTIES TIMEOUT 90)
endif()
