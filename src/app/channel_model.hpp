#pragma once

#include <mixeer/device.hpp>
#include <mixeer/sync_engine.hpp>

#include <QAbstractListModel>
#include <QtQmlIntegration>

// The device's channel slots, one row each, for the QML channel strips.
class ChannelModel : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("provided by DeviceController")
public:
    enum Role {
        KindRole = Qt::UserRole + 1,  // "fader" / "encoder"
        ValueRole,                    // 0..maxValue, writable
        MaxValueRole,
        MutedRole,                    // writable
        StatusRole,                   // mixeer::ChannelStatus as int
        StatusTextRole,
        UsableRole,                   // status "in use": can be set
        BindingRole,                  // "" / "output" / "input", writable
    };

    ChannelModel(mixeer::Device *device, mixeer::SyncEngine *sync, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    bool setData(const QModelIndex &index, const QVariant &value, int role) override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;
    QHash<int, QByteArray> roleNames() const override;

private:
    mixeer::Device *device_;
    mixeer::SyncEngine *sync_;
    int rows_ = 0;
};
