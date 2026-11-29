// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include "BaseConnectionWidget.h"
#include <QList>
#include <QPair>
#include <QSerialPort>
#include "../../../infra/io/SerialConfig.h" // For SerialConfig

class QComboBox;
class QPushButton;
class QLabel;
class QGridLayout;
class QResizeEvent;

class QString;

namespace infra::config {
class ISettingsService;
}

namespace ui::widgets {

class SerialConnectionWidget : public BaseConnectionWidget {
    Q_OBJECT

public:
    using DisplayState = BaseConnectionWidget::DisplayState;

    explicit SerialConnectionWidget(infra::config::ISettingsService* settingsService, QWidget *parent = nullptr);
    ~SerialConnectionWidget() override;

    [[nodiscard]] io::SerialConfig getConfig() const;
    [[nodiscard]] bool isTwoRowLayout() const noexcept { return isTwoRow_; }
    void setTwoRowLayout(bool twoRow);
    QSize minimumSizeHint() const override;

signals:
    void connectClicked(const io::SerialConfig& config);
    void flowControlChanged(QSerialPort::FlowControl flowControl);

public slots:
    void setConnected(bool connected) override;
    void refreshPorts();

protected:
    void loadSettings() override;
    void saveSettings() override;
    void resizeEvent(QResizeEvent* event) override;

    // Display-state template method hooks: Serial supplies the
    // per-state display strings and its own input-widget list; the skeleton
    // lives in BaseConnectionWidget::applyDisplayState().
    [[nodiscard]] StateDisplayInfo getStateDisplayInfo(DisplayState state) const override;
    void applyInputWidgetsState(bool enabled) override;

private:
    void setupUi();
    void applyLayoutMode(bool twoRow);
    void updateResponsiveLayout(int availableWidth);
    void retranslateUi() override;
    void stripOfflinePortEntries();
    void ensureOfflinePortEntry(const QString& portName);
    void startAsyncPortScan();
    void onAsyncPortScanFinished(const QList<QPair<QString, QString>>& ports);
    void applyAvailablePorts(const QList<QPair<QString, QString>>& ports, bool incremental);

    QGridLayout* gridLayout_ = nullptr;
    bool isTwoRow_ = true;
    bool portScanInFlight_ = false;
    QLabel* portLabel_ = nullptr;
    QComboBox* portCombo_ = nullptr;
    QPushButton* refreshBtn_ = nullptr;
    QLabel* baudLabel_ = nullptr;
    QComboBox* baudCombo_ = nullptr;
    QLabel* dataBitsLabel_ = nullptr;
    QComboBox* dataBitsCombo_ = nullptr;
    QLabel* parityLabel_ = nullptr;
    QComboBox* parityCombo_ = nullptr;
    QLabel* stopBitsLabel_ = nullptr;
    QComboBox* stopBitsCombo_ = nullptr;
    QLabel* flowControlLabel_ = nullptr;
    QComboBox* flowControlCombo_ = nullptr;
    bool suppressSettingsSave_ = false;
};

} // namespace ui::widgets
