// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include "NetworkConnectionWidget.h"

class QLineEdit;
class QSpinBox;
class QLabel;
class QGridLayout;
class QResizeEvent;

namespace infra::config {
class ISettingsService;
}

namespace ui::widgets {

class UdpConnectionWidget : public NetworkConnectionWidget {
    Q_OBJECT

public:
    using DisplayState = BaseConnectionWidget::DisplayState;

    explicit UdpConnectionWidget(infra::config::ISettingsService* settingsService, QWidget* parent = nullptr);
    ~UdpConnectionWidget() override;

    [[nodiscard]] QString getRemoteIp() const;
    [[nodiscard]] int getRemotePort() const;
    [[nodiscard]] bool isTwoRowLayout() const noexcept { return isTwoRow_; }
    [[nodiscard]] QSize minimumSizeHint() const override;
    void setRemotePeer(const QString& remoteIp, int remotePort);

signals:
    void bindClicked(const QString& localIp, int localPort,
                     const QString& remoteIp, int remotePort);
    void unbindClicked();
    void remotePeerEdited(const QString& remoteIp, int remotePort);
    void remotePeerCommitted(const QString& remoteIp, int remotePort);

protected:
    void loadSettings() override;
    void saveSettings() override;
    void setupProtocolUi() override;
    void updateProtocolUi() override;
    void setupButtonConnection() override;
    void retranslateUi() override;
    void applyInputWidgetsState(bool enabled) override;
    void resizeEvent(QResizeEvent* event) override;

    [[nodiscard]] StateDisplayInfo getStateDisplayInfo(DisplayState state) const override;
    [[nodiscard]] bool isActiveState(DisplayState state) const override;
    [[nodiscard]] DisplayState connectedState() const override;

private:
    void applyLayoutMode(bool twoRow);
    void updateResponsiveLayout(int availableWidth);

    QGridLayout* gridLayout_ = nullptr;
    bool isTwoRow_ = true;
    QLabel* remoteIpLabel_ = nullptr;
    QLineEdit* remoteIpEdit_ = nullptr;
    QLabel* remotePortLabel_ = nullptr;
    QSpinBox* remotePortEdit_ = nullptr;
};

} // namespace ui::widgets
