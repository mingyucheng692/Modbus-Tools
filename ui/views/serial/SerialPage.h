// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include <QWidget>
#include <functional>
#include "../../application/ChannelSessionController.h"
#include "../../../infra/io/IChannel.h"

class QEvent;
class QPushButton;

namespace infra::config {
class ISettingsService;
}

namespace ui::widgets {
class SerialConnectionWidget;
class ByteMonitorWidget;
class GenericInputWidget;
}

namespace ui::views::serial {

// Role: Self-contained serial port debugging page with hardware control lines and session lifecycle.
// Thread-safety: Single-threaded (bound to GUI main thread).
// Ownership: Owned by QObject parent hierarchy; delegates IO to ChannelSessionController.
class SerialPage : public QWidget {
    Q_OBJECT

public:
    using DisconnectAlertHandler = std::function<void()>;

    explicit SerialPage(infra::config::ISettingsService* settingsService, QWidget *parent = nullptr);
    ~SerialPage() noexcept override;

    void setDisconnectAlertHandler(DisconnectAlertHandler handler) noexcept;
    [[nodiscard]] bool isConnected() const noexcept;

signals:
    void unexpectedDisconnectDetected();
    void serialControlLinesApplied(bool dtr, bool rts);

public slots:
    void onConnectClicked(const io::SerialConfig& config);
    void onDisconnectClicked();
    void onWorkerStateChanged(io::ChannelState state, quint64 gen = 0);
    void onSessionSnapshotChanged(const application::SessionUiSnapshot& snap);
    void onWorkerError(const QString& deviceHint, io::ChannelErrorCode code, const QString& error);

private slots:
    void onDtrToggled(bool enabled);
    void onRtsToggled(bool enabled);

private:
    void setupUi();
    void setupConnections();
    void applyThemeStyles();
    void updateSerialControlLinesEnabled(bool serialControlLinesEnabled);
    [[nodiscard]] bool isHardwareFlowControl() const noexcept;
    void retranslateUi();
    void changeEvent(QEvent* event) override;

    infra::config::ISettingsService* settingsService_ = nullptr;
    application::ChannelSessionController sessionCtrl_;

    DisconnectAlertHandler disconnectAlertHandler_;

    // UI Components
    widgets::SerialConnectionWidget* connectionWidget_ = nullptr;
    QWidget* controlStrip_ = nullptr;
    QPushButton* dtrBtn_ = nullptr;
    QPushButton* rtsBtn_ = nullptr;

    widgets::ByteMonitorWidget* monitor_ = nullptr;
    widgets::GenericInputWidget* inputWidget_ = nullptr;
};

} // namespace ui::views::serial
