qt_add_executable(mixeer-companion
    main.cpp
)

qt_add_qml_module(mixeer-companion
    URI Mixeer.Companion
    QML_FILES
        qml/Main.qml
        qml/ChannelStrip.qml
        qml/AudioStrip.qml
    SOURCES
        channel_model.cpp channel_model.hpp
        device_controller.cpp device_controller.hpp
        audio_endpoint_controller.cpp audio_endpoint_controller.hpp
)

target_compile_definitions(mixeer-companion PRIVATE MIXEER_VERSION="${PROJECT_VERSION}")
target_link_libraries(mixeer-companion PRIVATE
    mixeer_protocol
    mixeer_audio
    mixeer_sync
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
)

install(TARGETS mixeer-companion RUNTIME DESTINATION bin)
