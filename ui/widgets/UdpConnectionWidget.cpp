// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "UdpConnectionWidget.h"
#include "Config.h"
#include "CollapsibleSection.h"
#include "common/SettingsKeys.h"
#include "infra/config/ISettingsService.h"
#include <QHBoxLayout>
#include <QBoxLayout>
#include <QGridLayout>
#include <QResizeEvent>
#include <QLabel>
#include <QLineEdit>
#include <QSpinBox>
#include <QCheckBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSizePolicy>

namespace ui::widgets {

using namespace core::common::settings_keys;

UdpConnectionWidget::UdpConnectionWidget(infra::config::ISettingsService* settingsService, QWidget* parent)
    : NetworkConnectionWidget(settingsService, parent) {
    // UDP needs extra remote-address controls inserted before the common
    // widgets (connectBtn, etc.). We do this before calling
    // setupNetworkUi() so the layout is built first.
    setupCommonUi();

    if (section_ && section_->contentWidget()) {
        if (ipEdit_) {
            ipEdit_->setObjectName(QStringLiteral("udpLocalIpEdit"));
            ipEdit_->setMinimumWidth(104);
        }
        if (portEdit_) portEdit_->setObjectName(QStringLiteral("udpLocalPortSpin"));

        remoteIpLabel_ = new QLabel(this);
        remoteIpEdit_ = new QLineEdit(this);
        remoteIpEdit_->setObjectName(QStringLiteral("udpRemoteIpEdit"));
        remoteIpEdit_->setMinimumWidth(104);
        remoteIpEdit_->setMaximumWidth(196);
        remoteIpEdit_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);

        remotePortLabel_ = new QLabel(this);
        remotePortEdit_ = new QSpinBox(this);
        remotePortEdit_->setObjectName(QStringLiteral("udpRemotePortSpin"));
        // 0 = unset remote port sentinel (displayed as "-"), not a valid wire port;
        // pre-send guard in ChannelSessionController classifies 0 as MissingUdpRemote,
        // while valid remote ports satisfy config::Network::kMinTcpPort..kMaxTcpPort.
        remotePortEdit_->setRange(0, config::Network::kMaxTcpPort);
        remotePortEdit_->setValue(0);
        remotePortEdit_->setButtonSymbols(QAbstractSpinBox::NoButtons);
        remotePortEdit_->setAlignment(Qt::AlignCenter);
        remotePortEdit_->setFixedWidth(54);
        remotePortEdit_->setSpecialValueText(QStringLiteral("-"));

        delete section_->contentWidget()->layout();
        gridLayout_ = new QGridLayout(section_->contentWidget());
        gridLayout_->setSizeConstraint(QLayout::SetNoConstraint);
        gridLayout_->setContentsMargins(4, 0, 4, 0);
        gridLayout_->setHorizontalSpacing(4);
        gridLayout_->setVerticalSpacing(2);
        applyLayoutMode(true);
    }

    // Now run the template-method setup
    setupProtocolUi();
    setupButtonConnection();
    loadSettings();
    updateProtocolUi();
    retranslateUi();
}

UdpConnectionWidget::~UdpConnectionWidget() = default;

QSize UdpConnectionWidget::minimumSizeHint() const {
    if (section_) {
        return QSize(320, section_->minimumSizeHint().height());
    }
    return NetworkConnectionWidget::minimumSizeHint();
}

void UdpConnectionWidget::resizeEvent(QResizeEvent* event) {
    NetworkConnectionWidget::resizeEvent(event);
    if (event) {
        updateResponsiveLayout(event->size().width());
    }
}

void UdpConnectionWidget::updateResponsiveLayout(int availableWidth) {
    if (availableWidth <= 0) {
        return;
    }
    static constexpr int kCollapseThreshold = 610;
    static constexpr int kExpandThreshold = 640;

    if (isTwoRow_ && availableWidth >= kExpandThreshold) {
        applyLayoutMode(false);
        updateGeometry();
        if (section_) section_->updateGeometry();
    } else if (!isTwoRow_ && availableWidth < kCollapseThreshold) {
        applyLayoutMode(true);
        updateGeometry();
        if (section_) section_->updateGeometry();
    }
}

void UdpConnectionWidget::applyLayoutMode(bool twoRow) {
    isTwoRow_ = twoRow;
    if (!gridLayout_) {
        return;
    }
    if (twoRow) {
        gridLayout_->addWidget(hostLabel_, 0, 0);
        gridLayout_->addWidget(ipEdit_, 0, 1);
        gridLayout_->addWidget(portLabel_, 0, 2);
        gridLayout_->addWidget(portEdit_, 0, 3);
        gridLayout_->addWidget(connectBtn_, 0, 4);
        gridLayout_->addWidget(statusLabel_, 0, 5);

        gridLayout_->addWidget(remoteIpLabel_, 1, 0);
        gridLayout_->addWidget(remoteIpEdit_, 1, 1);
        gridLayout_->addWidget(remotePortLabel_, 1, 2);
        gridLayout_->addWidget(remotePortEdit_, 1, 3);

        gridLayout_->setColumnStretch(10, 0);
        gridLayout_->setColumnStretch(6, 1);
        return;
    }

    gridLayout_->addWidget(hostLabel_, 0, 0);
    gridLayout_->addWidget(ipEdit_, 0, 1);
    gridLayout_->addWidget(portLabel_, 0, 2);
    gridLayout_->addWidget(portEdit_, 0, 3);
    gridLayout_->addWidget(remoteIpLabel_, 0, 4);
    gridLayout_->addWidget(remoteIpEdit_, 0, 5);
    gridLayout_->addWidget(remotePortLabel_, 0, 6);
    gridLayout_->addWidget(remotePortEdit_, 0, 7);
    gridLayout_->addWidget(connectBtn_, 0, 8);
    gridLayout_->addWidget(statusLabel_, 0, 9);

    gridLayout_->setColumnStretch(6, 0);
    gridLayout_->setColumnStretch(10, 1);
}

// ---- Protocol-specific UI ----

void UdpConnectionWidget::setupProtocolUi() {
    hostLabel_->setText(tr("Local:"));
    connectBtn_->setText(tr("Bind"));
    remoteIpLabel_->setText(tr("Remote:"));
    remotePortLabel_->setText(tr("Remote Port:"));
}

void UdpConnectionWidget::setupButtonConnection() {
    connect(connectBtn_, &QPushButton::clicked, this, [this]() {
        if (isActiveState(displayState_)) {
            emit unbindClicked();
        } else {
            saveSettings();
            emit bindClicked(ipEdit_->text(), portEdit_->value(),
                             remoteIpEdit_->text(), remotePortEdit_->value());
        }
    });

    auto onLiveRemoteChanged = [this]() {
        saveSettings();
        emit remotePeerEdited(getRemoteIp(), getRemotePort());
    };
    auto onRemoteCommit = [this]() {
        saveSettings();
        emit remotePeerCommitted(getRemoteIp(), getRemotePort());
    };
    connect(remoteIpEdit_, &QLineEdit::textChanged, this, onLiveRemoteChanged);
    connect(remotePortEdit_, qOverload<int>(&QSpinBox::valueChanged), this, onLiveRemoteChanged);
    connect(remoteIpEdit_, &QLineEdit::editingFinished, this, onRemoteCommit);
    connect(remotePortEdit_, &QSpinBox::editingFinished, this, onRemoteCommit);
}

QString UdpConnectionWidget::getRemoteIp() const {
    return remoteIpEdit_ ? remoteIpEdit_->text() : QString();
}

int UdpConnectionWidget::getRemotePort() const {
    return remotePortEdit_ ? remotePortEdit_->value() : 0;
}

void UdpConnectionWidget::setRemotePeer(const QString& remoteIp, int remotePort) {
    if (remoteIpEdit_) {
        QSignalBlocker blocker(remoteIpEdit_);
        remoteIpEdit_->setText(remoteIp);
    }
    if (remotePortEdit_) {
        QSignalBlocker blocker(remotePortEdit_);
        remotePortEdit_->setValue(qBound(0, remotePort, config::Network::kMaxTcpPort));
    }
    saveSettings();
    emit remotePeerCommitted(getRemoteIp(), getRemotePort());
}

void UdpConnectionWidget::applyInputWidgetsState(bool enabled) {
    NetworkConnectionWidget::applyInputWidgetsState(enabled);
    if (remoteIpEdit_) {
        remoteIpEdit_->setEnabled(true);
    }
    if (remotePortEdit_) {
        remotePortEdit_->setEnabled(true);
    }
}

// ---- Display State Data ----

StateDisplayInfo UdpConnectionWidget::getStateDisplayInfo(DisplayState state) const {
    const QString style = statusStyleForState(state);
    switch (state) {
    case DisplayState::Disconnected:
        return {tr("Bind"), tr("Disconnected"), style};
    case DisplayState::Connecting:
        return {tr("Unbind"), tr("Binding"), style};
    case DisplayState::Bound:
        return {tr("Unbind"), tr("Bound"), style};
    case DisplayState::Disconnecting:
        return {tr("Unbinding"), tr("Disconnecting"), style};
    default:
        return {};
    }
}

bool UdpConnectionWidget::isActiveState(DisplayState state) const {
    switch (state) {
    case DisplayState::Connecting:
    case DisplayState::Bound:
        return true;
    default:
        return false;
    }
}

NetworkConnectionWidget::DisplayState UdpConnectionWidget::connectedState() const {
    return DisplayState::Bound;
}

void UdpConnectionWidget::updateProtocolUi() {
    if (remoteIpLabel_) remoteIpLabel_->setVisible(true);
    if (remoteIpEdit_) remoteIpEdit_->setVisible(true);
    if (remotePortLabel_) remotePortLabel_->setVisible(true);
    if (remotePortEdit_) remotePortEdit_->setVisible(true);
    if (displayState_ == DisplayState::Disconnected && connectBtn_) {
        connectBtn_->setText(tr("Bind"));
    }
}

void UdpConnectionWidget::retranslateUi() {
    NetworkConnectionWidget::retranslateUi();
    if (hostLabel_) hostLabel_->setText(tr("Local:"));
    if (remoteIpLabel_) remoteIpLabel_->setText(tr("Remote:"));
    if (remotePortLabel_) remotePortLabel_->setText(tr("Remote Port:"));
}

// ---- Settings (UDP-specific remote fields) ----

void UdpConnectionWidget::loadSettings() {
    NetworkConnectionWidget::loadSettings();
    if (!settingsService_) return;
    if (!remoteIpEdit_ || !remotePortEdit_) return;

    QSignalBlocker b1(remoteIpEdit_);
    QSignalBlocker b2(remotePortEdit_);

    const QString remoteIpKey = settingsGroup_.isEmpty()
        ? QString::fromLatin1(kNetworkUdpRemoteIp)
        : makeKey(settingsGroup_, QLatin1StringView(suffixes::kRemoteIp));
    const QString remotePortKey = settingsGroup_.isEmpty()
        ? QString::fromLatin1(kNetworkUdpRemotePort)
        : makeKey(settingsGroup_, QLatin1StringView(suffixes::kRemotePort));

    remoteIpEdit_->setText(settingsService_->contains(remoteIpKey)
        ? settingsService_->value(remoteIpKey).toString()
        : QString());
    remotePortEdit_->setValue(settingsService_->contains(remotePortKey)
        ? settingsService_->value(remotePortKey).toInt()
        : 0);
}

void UdpConnectionWidget::saveSettings() {
    NetworkConnectionWidget::saveSettings();
    if (!settingsService_) return;

    const QString remoteIpKey = settingsGroup_.isEmpty()
        ? QString::fromLatin1(kNetworkUdpRemoteIp)
        : makeKey(settingsGroup_, QLatin1StringView(suffixes::kRemoteIp));
    const QString remotePortKey = settingsGroup_.isEmpty()
        ? QString::fromLatin1(kNetworkUdpRemotePort)
        : makeKey(settingsGroup_, QLatin1StringView(suffixes::kRemotePort));

    if (remoteIpEdit_) {
        settingsService_->setValue(remoteIpKey, remoteIpEdit_->text());
    }
    if (remotePortEdit_) {
        settingsService_->setValue(remotePortKey, remotePortEdit_->value());
    }
}

} // namespace ui::widgets
