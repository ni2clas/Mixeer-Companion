#include "audio_endpoint_controller.hpp"

AudioEndpointController::AudioEndpointController(mixeer::AudioBackend *backend,
                                                 mixeer::AudioDirection direction,
                                                 QObject *parent)
    : QObject(parent), backend_(backend), direction_(direction)
{
    connect(backend_, &mixeer::AudioBackend::endpointChanged, this,
            [this](mixeer::AudioDirection d) {
                if (d == direction_)
                    emit changed();
            });
    connect(backend_, &mixeer::AudioBackend::availableChanged, this,
            &AudioEndpointController::changed);
}

QString AudioEndpointController::title() const
{
    return direction_ == mixeer::AudioDirection::Output ? tr("Output") : tr("Input");
}
