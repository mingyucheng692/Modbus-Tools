// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>
#include "analyzer/FrameBuilderModel.h"

class QTimer;

namespace infra::config {
class ISettingsService;
}

namespace ui::application::tools {

struct FrameBuilderSettingsSnapshot {
    int protocolIndex = 0;
    QString slaveIdText = QStringLiteral("1");
    int functionIndex = 2;
    int addressBaseIndex = 0;
    QString startAddressText = QStringLiteral("0x0000");
    int quantity = 2;
    QString writeDataText = QStringLiteral("0001 0002");
    int dataFormatIndex = 0;
};

// Role: Coordinates Modbus Frame Builder settings persistence, coalesced rebuild timing,
//       and frame generation outputs via core::analyzer::frame_builder.
// Thread-safety: Single-threaded (bound to GUI thread).
// Ownership: Owned by QObject parent (ModbusFrameBuilderWidget).
class FrameBuilderPresenter : public QObject {
    Q_OBJECT

public:
    explicit FrameBuilderPresenter(QObject* parent = nullptr);
    ~FrameBuilderPresenter() override = default;

    void setSettingsService(infra::config::ISettingsService* settingsService);

    [[nodiscard]] FrameBuilderSettingsSnapshot loadSettings() const;
    void saveSettings(const FrameBuilderSettingsSnapshot& settings) const;

    void scheduleRebuild(const ::modbus::analyzer::frame_builder::FrameBuildRequest& request);
    [[nodiscard]] ::modbus::analyzer::frame_builder::FrameBuildOutput buildNow(
        const ::modbus::analyzer::frame_builder::FrameBuildRequest& request);

    [[nodiscard]] bool hasValidFrame() const noexcept { return !currentAdu_.isEmpty(); }
    [[nodiscard]] bool isRebuildPending() const noexcept;
    [[nodiscard]] QString currentSpacedHex() const { return currentSpacedHex_; }
    [[nodiscard]] QString formatHexCopy(bool spaced) const;
    [[nodiscard]] QString formatCArrayCopy() const;

signals:
    void frameBuilt(const ::modbus::analyzer::frame_builder::FrameBuildOutput& output);

private slots:
    void onRebuildTimerTimeout();

private:
    infra::config::ISettingsService* settingsService_ = nullptr;
    QTimer* rebuildTimer_ = nullptr;
    ::modbus::analyzer::frame_builder::FrameBuildRequest pendingRequest_;
    QByteArray currentAdu_;
    QString currentSpacedHex_;
    ::modbus::analyzer::frame_builder::FrameProtocol currentProtocol_ =
        ::modbus::analyzer::frame_builder::FrameProtocol::Rtu;
};

} // namespace ui::application::tools
