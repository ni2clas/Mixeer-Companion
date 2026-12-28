# The host side of the Mixeer protocol: framing, messages, transports and the
# device session. No GUI, so it can be tested and reused on its own.
qt_add_library(mixeer_protocol STATIC
    framing.cpp
    messages.cpp
    device.cpp
    serial_transport.cpp
    process_transport.cpp
    include/mixeer/framing.hpp
    include/mixeer/messages.hpp
    include/mixeer/device.hpp
    include/mixeer/transport.hpp
    include/mixeer/serial_transport.hpp
    include/mixeer/process_transport.hpp
)
target_include_directories(mixeer_protocol PUBLIC include)
target_link_libraries(mixeer_protocol PUBLIC Qt6::Core Qt6::SerialPort)
