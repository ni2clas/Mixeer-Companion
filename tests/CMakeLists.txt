function(mixeer_test name)
    qt_add_executable(${name} ${name}.cpp ${ARGN})
    target_link_libraries(${name} PRIVATE mixeer_protocol Qt6::Test)
    add_test(NAME ${name} COMMAND ${name})
endfunction()

mixeer_test(tst_framing)
mixeer_test(tst_messages)
mixeer_test(tst_device fake_transport.hpp)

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
    mixeer_test(tst_pulse)
    target_link_libraries(tst_pulse PRIVATE mixeer_audio)
    set_tests_properties(tst_pulse PROPERTIES TIMEOUT 60)
endif()
