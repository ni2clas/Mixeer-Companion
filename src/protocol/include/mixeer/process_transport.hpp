#pragma once

#include "mixeer/transport.hpp"

#include <QProcess>
#include <QStringList>

namespace mixeer {

// The firmware's native64 simulator (make -C firmware BOARD=native64), which
// speaks the protocol on its stdin / stdout. For development and tests.
class ProcessTransport final : public Transport {
    Q_OBJECT
public:
    explicit ProcessTransport(QString program, QStringList arguments = {},
                              QObject *parent = nullptr);
    ~ProcessTransport() override;

    void open() override;
    void close() override;
    bool isOpen() const override;
    void write(const QByteArray &data) override;
    QString name() const override { return QStringLiteral("simulator"); }

private:
    void kill();

    QString program_;
    QStringList arguments_;
    QProcess process_;
    bool closing_ = false;
    qint64 group_ = 0;  // process group of the simulator, 0 if none
};

}  // namespace mixeer
