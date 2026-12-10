// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "NetworkConnectionWidget.h"
#include "CollapsibleSection.h"
#include "common/SettingsKeys.h"
#include "infra/config/ISettingsService.h"
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QSpinBox>
#include <QCheckBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSizePolicy>


namespace ui::widgets {

NetworkConnectionWidget::NetworkConnectionWidget(infra::config::ISettingsService* settingsService, QWidget* parent)
    : BaseConnectionWidget(settingsService, parent) {
}

NetworkConnectionWidget::~NetworkConnectionWidget() = default;

void NetworkConnectionWidget::setupCommonUi() {
    auto* layout = setupBaseUi();

    // IP Address
    hostLabel_ = new QLabel(this);
    layout->addWidget(hostLabel_);
    ipEdit_ = new QLineEdit(this);
    ipEdit_->setMinimumWidth(128);
    ipEdit_->setMaximumWidth(196);
    ipEdit_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    layout->addWidget(ipEdit_);

    // Port
    portLabel_ = new QLabel(this);
    layout->addWidget(portLabel_);
    portEdit_ = new QSpinBox(this);
    portEdit_->setRange(config::Network::kMinTcpPort,
                        config::Network::kMaxTcpPort);
    portEdit_->setValue(defaultPort_);
    portEdit_->setButtonSymbols(QAbstractSpinBox::NoButtons);
    portEdit_->setAlignment(Qt::AlignCenter);
    portEdit_->setFixedWidth(54);
    layout->addWidget(portEdit_);

    // Common widgets (connectBtn, statusLabel)
    createCommonWidgets(section_->contentWidget());

    layout->addSpacing(4);
    layout->addWidget(connectBtn_);
    layout->addWidget(statusLabel_);

    layout->addStretch(1);
    auto* mainLayout = qobject_cast<QHBoxLayout*>(this->layout());
    if (mainLayout) {
        mainLayout->addWidget(section_);
    }

    setupCommonConnections();

    connect(ipEdit_, &QLineEdit::textChanged, this, &NetworkConnectionWidget::saveSettings);
    connect(portEdit_, qOverload<int>(&QSpinBox::valueChanged), this, &NetworkConnectionWidget::saveSettings);
}

void NetworkConnectionWidget::setDefaultPort(int port) {
    defaultPort_ = port;
    if (!portEdit_) return;
    if (settingsGroup_.isEmpty()) {
        portEdit_->setValue(port);
        return;
    }
    using namespace core::common::settings_keys;
    const QString key = makeKey(settingsGroup_, QLatin1StringView(suffixes::kPort));
    if (!settingsService_ || !settingsService_->contains(key)) {
        portEdit_->setValue(port);
        if (settingsService_) {
            settingsService_->setValue(key, port);
        }
    } else {
        portEdit_->setValue(settingsService_->value(key).toInt());
    }
}

QString NetworkConnectionWidget::getIpAddress() const {
    return ipEdit_->text();
}

int NetworkConnectionWidget::getPort() const {
    return portEdit_->value();
}

void NetworkConnectionWidget::loadSettings() {
    loadCommonSettings();
    if (settingsGroup_.isEmpty() || !settingsService_) return;
    QSignalBlocker b1(ipEdit_);
    QSignalBlocker b2(portEdit_);

    using namespace core::common::settings_keys;
    const QString ipKey = makeKey(settingsGroup_, QLatin1StringView(suffixes::kIp));
    const QString portKey = makeKey(settingsGroup_, QLatin1StringView(suffixes::kPort));

    ipEdit_->setText(settingsService_->contains(ipKey)
        ? settingsService_->value(ipKey).toString()
        : QString());
    portEdit_->setValue(settingsService_->contains(portKey)
        ? settingsService_->value(portKey).toInt()
        : defaultPort_);
}

void NetworkConnectionWidget::saveSettings() {
    saveCommonSettings();
    if (settingsGroup_.isEmpty() || !settingsService_) return;
    using namespace core::common::settings_keys;
    settingsService_->setValue(makeKey(settingsGroup_, QLatin1StringView(suffixes::kIp)), ipEdit_->text());
    settingsService_->setValue(makeKey(settingsGroup_, QLatin1StringView(suffixes::kPort)), portEdit_->value());
}

void NetworkConnectionWidget::retranslateUi() {
    BaseConnectionWidget::retranslateUi();
    if (portLabel_) {
        portLabel_->setText(tr("Port:"));
    }
}

// ---- Template Methods ----

void NetworkConnectionWidget::setupNetworkUi() {
    setupCommonUi();
    setupProtocolUi();
    setupButtonConnection();
    loadSettings();
    updateProtocolUi();
    retranslateUi();
}

void NetworkConnectionWidget::setConnected(bool connected) {
    if (!connected) {
        setDisplayState(DisplayState::Disconnected);
        return;
    }
    setDisplayState(connectedState());
}

void NetworkConnectionWidget::applyInputWidgetsState(bool enabled) {
    // Network-specific input widgets only; connectBtn_ is handled by the base skeleton.
    ipEdit_->setEnabled(enabled);
    portEdit_->setEnabled(enabled);
}

} // namespace ui::widgets
