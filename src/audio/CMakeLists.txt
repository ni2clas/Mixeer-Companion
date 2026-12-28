# The computer's audio: volume and mute of the default output and input.
qt_add_library(mixeer_audio STATIC
    include/mixeer/audio_backend.hpp
)
target_include_directories(mixeer_audio PUBLIC include)
target_link_libraries(mixeer_audio PUBLIC Qt6::Core)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(LIBPULSE REQUIRED IMPORTED_TARGET libpulse)
    target_sources(mixeer_audio PRIVATE
        pulse_backend.cpp
        include/mixeer/pulse_backend.hpp
    )
    target_link_libraries(mixeer_audio PRIVATE PkgConfig::LIBPULSE)
    target_compile_definitions(mixeer_audio PUBLIC MIXEER_HAVE_PULSE)
else()
    target_sources(mixeer_audio PRIVATE null_backend.cpp)
endif()
