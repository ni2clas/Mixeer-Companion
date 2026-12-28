# Binds Mixeer channels to the computer's audio and keeps both in step.
qt_add_library(mixeer_sync STATIC
    sync_engine.cpp
    include/mixeer/sync_engine.hpp
)
target_include_directories(mixeer_sync PUBLIC include)
target_link_libraries(mixeer_sync PUBLIC mixeer_protocol mixeer_audio)
