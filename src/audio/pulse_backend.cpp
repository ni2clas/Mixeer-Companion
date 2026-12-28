#include "mixeer/pulse_backend.hpp"

#include <QLoggingCategory>
#include <QMetaObject>

#include <pulse/pulseaudio.h>

#include <algorithm>
#include <cmath>

Q_LOGGING_CATEGORY(lcPulse, "mixeer.pulse")

namespace mixeer {

// Lives as long as its pa_context. Its fields other than `backend` and
// `generation` are touched on the PulseAudio thread only.
struct PulseBackend::Connection {
    Connection(PulseBackend *b, int gen) : backend(b), generation(gen) {}

    PulseBackend *backend;
    int generation;
    pa_context *context = nullptr;
    std::array<QByteArray, 2> defaultName;  // [output, input] as the server names them

    template<typename F>
    void post(F &&f)
    {
        QMetaObject::invokeMethod(backend, std::forward<F>(f), Qt::QueuedConnection);
    }

    static int slot(AudioDirection d) { return d == AudioDirection::Output ? 0 : 1; }

    // --- callbacks, on the PulseAudio thread ---

    static void onState(pa_context *c, void *userdata)
    {
        auto *self = static_cast<Connection *>(userdata);
        const int gen = self->generation;
        PulseBackend *b = self->backend;
        switch (pa_context_get_state(c)) {
        case PA_CONTEXT_READY: {
            pa_context_set_subscribe_callback(c, &Connection::onEvent, self);
            const auto mask = pa_subscription_mask_t(PA_SUBSCRIPTION_MASK_SERVER
                                                     | PA_SUBSCRIPTION_MASK_SINK
                                                     | PA_SUBSCRIPTION_MASK_SOURCE);
            if (pa_operation *op = pa_context_subscribe(c, mask, nullptr, nullptr))
                pa_operation_unref(op);
            self->queryServer();
            self->post([b, gen] { b->onReady(gen); });
            break;
        }
        case PA_CONTEXT_FAILED:
        case PA_CONTEXT_TERMINATED: {
            const QString reason = QString::fromUtf8(pa_strerror(pa_context_errno(c)));
            self->post([b, gen, reason] { b->onLost(gen, reason); });
            break;
        }
        default:
            break;
        }
    }

    void queryServer()
    {
        if (pa_operation *op = pa_context_get_server_info(context, &Connection::onServerInfo, this))
            pa_operation_unref(op);
    }

    static void onServerInfo(pa_context *c, const pa_server_info *info, void *userdata)
    {
        auto *self = static_cast<Connection *>(userdata);
        if (!info)
            return;
        const std::array<const char *, 2> names = {info->default_sink_name,
                                                   info->default_source_name};
        for (int i = 0; i < 2; ++i) {
            const auto dir = i == 0 ? AudioDirection::Output : AudioDirection::Input;
            self->defaultName[i] = names[i] ? QByteArray(names[i]) : QByteArray();
            if (self->defaultName[i].isEmpty()) {
                self->postEndpoint(dir, AudioEndpoint{}, {});
                continue;
            }
            pa_operation *op =
                i == 0 ? pa_context_get_sink_info_by_name(c, names[i], &Connection::onSink, self)
                       : pa_context_get_source_info_by_name(c, names[i], &Connection::onSource,
                                                            self);
            if (op)
                pa_operation_unref(op);
        }
    }

    static void onEvent(pa_context *c, pa_subscription_event_type_t t, uint32_t index,
                        void *userdata)
    {
        auto *self = static_cast<Connection *>(userdata);
        const int facility = t & PA_SUBSCRIPTION_EVENT_FACILITY_MASK;
        const int type = t & PA_SUBSCRIPTION_EVENT_TYPE_MASK;
        if (facility == PA_SUBSCRIPTION_EVENT_SERVER) {
            self->queryServer();  // the default sink or source may have changed
            return;
        }
        // a removed default is followed by a server event with the new one
        if (type == PA_SUBSCRIPTION_EVENT_REMOVE)
            return;
        pa_operation *op = nullptr;
        if (facility == PA_SUBSCRIPTION_EVENT_SINK)
            op = pa_context_get_sink_info_by_index(c, index, &Connection::onSink, self);
        else if (facility == PA_SUBSCRIPTION_EVENT_SOURCE)
            op = pa_context_get_source_info_by_index(c, index, &Connection::onSource, self);
        if (op)
            pa_operation_unref(op);
    }

    static void onSink(pa_context *, const pa_sink_info *info, int eol, void *userdata)
    {
        if (eol || !info)
            return;
        static_cast<Connection *>(userdata)->onDevice(AudioDirection::Output, info->name,
                                                      info->description, info->volume,
                                                      info->mute);
    }

    static void onSource(pa_context *, const pa_source_info *info, int eol, void *userdata)
    {
        if (eol || !info)
            return;
        static_cast<Connection *>(userdata)->onDevice(AudioDirection::Input, info->name,
                                                      info->description, info->volume,
                                                      info->mute);
    }

    void onDevice(AudioDirection dir, const char *name, const char *description,
                  const pa_cvolume &volume, int mute)
    {
        // only the default devices matter (events come for all of them)
        if (!name || defaultName[slot(dir)] != name)
            return;
        AudioEndpoint e;
        e.present = true;
        e.id = QString::fromUtf8(name);
        e.description = QString::fromUtf8(description ? description : name);
        e.volume = double(pa_cvolume_max(&volume)) / double(PA_VOLUME_NORM);
        e.muted = mute != 0;
        QList<quint32> channels;
        for (int i = 0; i < volume.channels; ++i)
            channels.append(volume.values[i]);
        postEndpoint(dir, e, channels);
    }

    void postEndpoint(AudioDirection dir, const AudioEndpoint &e, const QList<quint32> &channels)
    {
        PulseBackend *b = backend;
        const int gen = generation;
        post([b, gen, dir, e, channels] { b->onEndpoint(gen, dir, e, channels); });
    }

    // userdata of the set operations. At most one per direction and kind
    // is in flight, so they live here instead of being allocated per call
    // (a cancelled operation never calls back, which would leak them).
    struct Op {
        Connection *connection;
        AudioDirection direction;
        bool isVolume;
    };
    std::array<Op, 4> ops = {Op{this, AudioDirection::Output, true},
                             Op{this, AudioDirection::Output, false},
                             Op{this, AudioDirection::Input, true},
                             Op{this, AudioDirection::Input, false}};
    Op *op(AudioDirection d, bool isVolume) { return &ops[slot(d) * 2 + (isVolume ? 0 : 1)]; }

    static void onSuccess(pa_context *, int success, void *userdata)
    {
        const auto *op = static_cast<const Op *>(userdata);
        PulseBackend *b = op->connection->backend;
        const int gen = op->connection->generation;
        const AudioDirection dir = op->direction;
        const bool isVolume = op->isVolume;
        op->connection->post(
            [b, gen, dir, isVolume, success] { b->onOperationDone(gen, dir, isVolume, success); });
    }
};

std::unique_ptr<AudioBackend> createAudioBackend(QObject *parent)
{
    return std::make_unique<PulseBackend>(QString(), parent);
}

PulseBackend::PulseBackend(const QString &server, QObject *parent)
    : AudioBackend(parent), server_(server.toUtf8())
{
    reconnect_.setSingleShot(true);
    reconnect_.setInterval(2000);
    connect(&reconnect_, &QTimer::timeout, this, &PulseBackend::connectToServer);

    mainloop_ = pa_threaded_mainloop_new();
    pa_threaded_mainloop_set_name(mainloop_, "mixeer-pulse");
    if (pa_threaded_mainloop_start(mainloop_) < 0) {
        qCWarning(lcPulse) << "cannot start the PulseAudio thread";
        pa_threaded_mainloop_free(mainloop_);
        mainloop_ = nullptr;
        return;
    }
    connectToServer();
}

PulseBackend::~PulseBackend()
{
    if (!mainloop_)
        return;
    disconnectFromServer();
    pa_threaded_mainloop_stop(mainloop_);
    pa_threaded_mainloop_free(mainloop_);
}

void PulseBackend::connectToServer()
{
    if (!mainloop_ || connection_)
        return;
    pa_threaded_mainloop_lock(mainloop_);

    pa_proplist *props = pa_proplist_new();
    pa_proplist_sets(props, PA_PROP_APPLICATION_NAME, "Mixeer Companion");
    pa_proplist_sets(props, PA_PROP_APPLICATION_ID, "mixeer-companion");
    pa_proplist_sets(props, PA_PROP_APPLICATION_ICON_NAME, "audio-volume-high");
    pa_context *context = pa_context_new_with_proplist(pa_threaded_mainloop_get_api(mainloop_),
                                                       "Mixeer Companion", props);
    pa_proplist_free(props);

    connection_ = new Connection(this, ++generation_);
    connection_->context = context;
    pa_context_set_state_callback(context, &Connection::onState, connection_);
    // NOAUTOSPAWN: never start a sound server of our own
    if (pa_context_connect(context, server_.isEmpty() ? nullptr : server_.constData(),
                           PA_CONTEXT_NOAUTOSPAWN, nullptr)
        < 0) {
        const QString reason = QString::fromUtf8(pa_strerror(pa_context_errno(context)));
        pa_threaded_mainloop_unlock(mainloop_);
        onLost(generation_, reason);
        return;
    }
    pa_threaded_mainloop_unlock(mainloop_);
}

void PulseBackend::disconnectFromServer()
{
    if (!connection_)
        return;
    pa_threaded_mainloop_lock(mainloop_);
    pa_context *c = connection_->context;
    pa_context_set_state_callback(c, nullptr, nullptr);
    pa_context_set_subscribe_callback(c, nullptr, nullptr);
    pa_context_disconnect(c);  // cancels its operations: no callbacks after this
    pa_context_unref(c);
    pa_threaded_mainloop_unlock(mainloop_);
    delete connection_;
    connection_ = nullptr;
}

AudioEndpoint PulseBackend::endpoint(AudioDirection direction) const
{
    return side(direction).endpoint;
}

void PulseBackend::onReady(int generation)
{
    if (generation != generation_)
        return;
    qCInfo(lcPulse) << "connected to the sound server";
    available_ = true;
    emit availableChanged(true);
}

void PulseBackend::onLost(int generation, const QString &reason)
{
    if (generation != generation_)
        return;
    qCInfo(lcPulse) << "sound server connection lost:" << reason;
    disconnectFromServer();
    for (auto dir : {AudioDirection::Output, AudioDirection::Input}) {
        Side &s = side(dir);
        s.volumeInFlight = s.muteInFlight = false;
        s.nextVolume.reset();
        s.nextMute.reset();
        s.channelVolumes.clear();
        updateEndpoint(dir, AudioEndpoint{});
    }
    if (available_) {
        available_ = false;
        emit availableChanged(false);
    }
    reconnect_.start();
}

void PulseBackend::onEndpoint(int generation, AudioDirection direction,
                              const AudioEndpoint &endpoint, const QList<quint32> &channelVolumes)
{
    if (generation != generation_)
        return;
    Side &s = side(direction);
    if (s.endpoint.id != endpoint.id) {
        // another device: what was queued was meant for the old one
        s.nextVolume.reset();
        s.nextMute.reset();
    }
    s.channelVolumes = channelVolumes;
    updateEndpoint(direction, endpoint);
}

void PulseBackend::updateEndpoint(AudioDirection direction, const AudioEndpoint &endpoint)
{
    Side &s = side(direction);
    if (s.endpoint == endpoint)
        return;
    s.endpoint = endpoint;
    emit endpointChanged(direction);
}

void PulseBackend::onOperationDone(int generation, AudioDirection direction, bool isVolume, bool ok)
{
    if (generation != generation_)
        return;
    if (!ok)
        qCInfo(lcPulse) << "the sound server refused a" << (isVolume ? "volume" : "mute")
                        << "change";
    Side &s = side(direction);
    if (isVolume) {
        s.volumeInFlight = false;
        if (s.nextVolume) {
            const double v = *s.nextVolume;
            s.nextVolume.reset();
            sendVolume(direction, v);
        }
    } else {
        s.muteInFlight = false;
        if (s.nextMute) {
            const bool m = *s.nextMute;
            s.nextMute.reset();
            sendMute(direction, m);
        }
    }
}

void PulseBackend::setVolume(AudioDirection direction, double volume)
{
    Side &s = side(direction);
    if (!available_ || !s.endpoint.present)
        return;
    volume = std::clamp(volume, 0.0, 1.0);
    if (s.volumeInFlight)
        s.nextVolume = volume;
    else
        sendVolume(direction, volume);
}

void PulseBackend::setMuted(AudioDirection direction, bool muted)
{
    Side &s = side(direction);
    if (!available_ || !s.endpoint.present)
        return;
    if (s.muteInFlight)
        s.nextMute = muted;
    else
        sendMute(direction, muted);
}

void PulseBackend::sendVolume(AudioDirection direction, double volume)
{
    Side &s = side(direction);
    if (!connection_ || !s.endpoint.present)
        return;

    pa_cvolume cv;
    pa_cvolume_init(&cv);
    cv.channels = uint8_t(std::min<qsizetype>(s.channelVolumes.size(), PA_CHANNELS_MAX));
    for (int i = 0; i < cv.channels; ++i)
        cv.values[i] = s.channelVolumes.at(i);
    const auto target = pa_volume_t(std::lround(volume * PA_VOLUME_NORM));
    if (cv.channels == 0)
        pa_cvolume_set(&cv, 1, target);
    else
        pa_cvolume_scale(&cv, target);  // keeps the balance; all equal if all were 0

    const QByteArray name = s.endpoint.id.toUtf8();
    void *op = connection_->op(direction, true);
    pa_threaded_mainloop_lock(mainloop_);
    pa_context *c = connection_->context;
    pa_operation *o =
        direction == AudioDirection::Output
            ? pa_context_set_sink_volume_by_name(c, name.constData(), &cv,
                                                 &Connection::onSuccess, op)
            : pa_context_set_source_volume_by_name(c, name.constData(), &cv,
                                                   &Connection::onSuccess, op);
    pa_threaded_mainloop_unlock(mainloop_);
    if (!o)
        return;
    pa_operation_unref(o);
    s.volumeInFlight = true;
}

void PulseBackend::sendMute(AudioDirection direction, bool muted)
{
    Side &s = side(direction);
    if (!connection_ || !s.endpoint.present)
        return;
    const QByteArray name = s.endpoint.id.toUtf8();
    void *op = connection_->op(direction, false);
    pa_threaded_mainloop_lock(mainloop_);
    pa_context *c = connection_->context;
    pa_operation *o =
        direction == AudioDirection::Output
            ? pa_context_set_sink_mute_by_name(c, name.constData(), muted,
                                               &Connection::onSuccess, op)
            : pa_context_set_source_mute_by_name(c, name.constData(), muted,
                                                 &Connection::onSuccess, op);
    pa_threaded_mainloop_unlock(mainloop_);
    if (!o)
        return;
    pa_operation_unref(o);
    s.muteInFlight = true;
}

}  // namespace mixeer
