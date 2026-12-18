// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once
#include "core/Config.h"
#include "BufferedWritingChannel.h"
#include "SerialConfig.h"
#include <QSerialPort>

class QIODevice;

namespace io {

// Role: Provides buffered, non-blocking serial communication wrapping QSerialPort.
// Thread-safety: Thread-compatible. All operations must run on its affinity thread.
// Ownership: Manages private QSerialPort instance; owned by unique_ptr / shared_ptr.
class SerialChannel : public BufferedWritingChannel {
public:
    SerialChannel();
    ~SerialChannel() noexcept override;

    ChannelKind kind() const override { return ChannelKind::Serial; }
    bool open() override;
    void moveToThread(QThread* thread) override;
    void close() override;

    void setConfig(const SerialConfig& config);

    // Control signals
    bool setDtr(bool set);
    bool setRts(bool set);
    bool setSerialControl(SerialSignal signal, bool value) override;

    [[nodiscard]] static ChannelError mapSerialError(QSerialPort::SerialPortError error,
                                                     const QString& portName,
                                                     const QString& rawMessage);

protected:
    QIODevice* device() override { return &serial_; }
    bool isWritable() const override {
        return state() == ChannelState::Open && serial_.isOpen();
    }
    QString logContext() const override;
    QString errorPrefix() const override { return QStringLiteral("Serial"); }
    void onChannelError() override;
    void onErrorOccurred(QSerialPort::SerialPortError error);

private:
    void onReadyRead();

    QSerialPort serial_;
    SerialConfig config_;
};

}
