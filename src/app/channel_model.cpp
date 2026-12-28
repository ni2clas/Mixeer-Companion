#include "channel_model.hpp"

using mixeer::ChannelKind;
using mixeer::ChannelStatus;

ChannelModel::ChannelModel(mixeer::Device *device, mixeer::SyncEngine *sync, QObject *parent)
    : QAbstractListModel(parent), device_(device), sync_(sync)
{
    connect(sync_, &mixeer::SyncEngine::bindingsChanged, this, [this] {
        if (rows_ > 0)
            emit dataChanged(index(0), index(rows_ - 1), {BindingRole});
    });
    connect(device_, &mixeer::Device::channelsReset, this, [this] {
        beginResetModel();
        rows_ = int(device_->channels().size());
        endResetModel();
    });
    connect(device_, &mixeer::Device::disconnected, this, [this] {
        beginResetModel();
        rows_ = 0;
        endResetModel();
    });
    connect(device_, &mixeer::Device::channelChanged, this, [this](int ch) {
        if (ch < rows_)
            emit dataChanged(index(ch), index(ch));
    });
}

int ChannelModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : rows_;
}

QVariant ChannelModel::data(const QModelIndex &index, int role) const
{
    const int row = index.row();
    if (!index.isValid() || row >= rows_ || row >= device_->channels().size())
        return {};
    const mixeer::ChannelState &ch = device_->channels().at(row);
    const auto &kinds = device_->info().kinds;
    const ChannelKind kind = row < kinds.size() ? kinds.at(row) : ChannelKind::Fader;

    switch (role) {
    case Qt::DisplayRole:
        return tr("Channel %1").arg(row + 1);
    case KindRole:
        return kind == ChannelKind::Encoder ? QStringLiteral("encoder") : QStringLiteral("fader");
    case ValueRole:
        return ch.value;
    case MaxValueRole:
        return device_->info().maxValue;
    case MutedRole:
        return ch.muted;
    case StatusRole:
        return int(ch.status);
    case StatusTextRole:
        return mixeer::describe(ch.status);
    case UsableRole:
        return ch.status == ChannelStatus::InUse;
    case BindingRole: {
        const auto b = sync_->binding(row);
        if (!b)
            return QString();
        return *b == mixeer::AudioDirection::Output ? QStringLiteral("output")
                                                    : QStringLiteral("input");
    }
    default:
        return {};
    }
}

bool ChannelModel::setData(const QModelIndex &index, const QVariant &value, int role)
{
    if (!index.isValid() || index.row() >= rows_)
        return false;
    switch (role) {
    case ValueRole:
        device_->setValue(index.row(), qRound(value.toDouble()));
        return true;
    case MutedRole:
        device_->setMute(index.row(), value.toBool());
        return true;
    case BindingRole: {
        const QString b = value.toString();
        if (b == QLatin1String("output"))
            sync_->setBinding(index.row(), mixeer::AudioDirection::Output);
        else if (b == QLatin1String("input"))
            sync_->setBinding(index.row(), mixeer::AudioDirection::Input);
        else
            sync_->setBinding(index.row(), std::nullopt);
        return true;
    }
    default:
        return false;
    }
}

Qt::ItemFlags ChannelModel::flags(const QModelIndex &index) const
{
    return QAbstractListModel::flags(index) | Qt::ItemIsEditable;
}

QHash<int, QByteArray> ChannelModel::roleNames() const
{
    return {
        {Qt::DisplayRole, "name"},
        {KindRole, "kind"},
        {ValueRole, "value"},
        {MaxValueRole, "maxValue"},
        {MutedRole, "muted"},
        {StatusRole, "status"},
        {StatusTextRole, "statusText"},
        {UsableRole, "usable"},
        {BindingRole, "binding"},
    };
}
