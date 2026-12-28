// Platforms without an audio backend yet: never available.
#include "mixeer/audio_backend.hpp"

namespace mixeer {

namespace {
class NullBackend final : public AudioBackend {
public:
    using AudioBackend::AudioBackend;
    bool isAvailable() const override { return false; }
    AudioEndpoint endpoint(AudioDirection) const override { return {}; }
    void setVolume(AudioDirection, double) override {}
    void setMuted(AudioDirection, bool) override {}
};
}  // namespace

std::unique_ptr<AudioBackend> createAudioBackend(QObject *parent)
{
    return std::make_unique<NullBackend>(parent);
}

}  // namespace mixeer
