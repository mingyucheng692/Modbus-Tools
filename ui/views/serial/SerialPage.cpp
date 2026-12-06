// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "SerialPage.h"
#include "core/common/SettingsKeys.h"
#include "infra/config/ISettingsService.h"
#include "../../widgets/SerialConnectionWidget.h"
#include "../../widgets/ByteMonitorWidget.h"
#include "../../widgets/GenericInputWidget.h"
#include "../../common/ChannelSessionViewBinding.h"
#include "../../common/ThemeUi.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QEvent>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSplitter>

namespace ui::views::serial {

namespace {

QString formatSerialMilestone(const io::SerialConfig& config) {
    QChar parityChar = QLatin1Char('N');
    switch (config.parity) {
    case QSerialPort::EvenParity: parityChar = QLatin1Char('E'); break;
    case QSerialPort::OddParity: parityChar = QLatin1Char('O'); break;
    case QSerialPort::SpaceParity: parityChar = QLatin1Char('S'); break;
    case QSerialPort::MarkParity: parityChar = QLatin1Char('M'); break;
    default: break;
    }
    const QString stopStr = (config.stopBits == QSerialPort::OneAndHalfStop)
        ? QStringLiteral("1.5")
        : (config.stopBits == QSerialPort::TwoStop ? QStringLiteral("2") : QStringLiteral("1"));
    QString flowStr = QStringLiteral("None");
    if (config.flowControl == QSerialPort::HardwareControl) {
        flowStr = QStringLiteral("RTS/CTS");
    } else if (config.flowControl == QSerialPort::SoftwareControl) {
        flowStr = QStringLiteral("XON/XOFF");
    }
    return QStringLiteral("%1 (%2, %3%4%5, Flow: %6)")
        .arg(config.portName)
        .arg(config.baudRate)
        .arg(config.dataBits)
        .arg(parityChar)
        .arg(stopStr)
        .arg(flowStr);
}

} // namespace

SerialPage::SerialPage(infra::config::ISettingsService* settingsService, QWidget *parent)
    : QWidget(parent),
      settingsService_(settingsService),
      sessionCtrl_(this),
      disconnectAlertHandler_([this]() {
          if (monitor_) {
              monitor_->appendWarn(tr("Connection lost unexpectedly"));
          }
      }) {
    setupUi();
}

SerialPage::~SerialPage() noexcept {
    sessionCtrl_.shutdown();
}

void SerialPage::setDisconnectAlertHandler(DisconnectAlertHandler handler) noexcept {
    disconnectAlertHandler_ = std::move(handler);
}

bool SerialPage::isConnected() const noexcept {
    return sessionCtrl_.state() == io::ChannelState::Open;
}

void SerialPage::setupUi() {
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(4, 4, 4, 4);
    mainLayout->setSpacing(4);

    // 1. Top Bar: Connection Settings + Compact Frameless DTR/RTS Strip
    auto* topLayout = new QHBoxLayout();
    topLayout->setContentsMargins(0, 0, 0, 0);
    topLayout->setSpacing(4);
    topLayout->setAlignment(Qt::AlignTop);

    connectionWidget_ = new widgets::SerialConnectionWidget(settingsService_, this);
    connectionWidget_->setSettingsGroup(QStringLiteral("serial"));
    topLayout->addWidget(connectionWidget_, 1);

    controlStrip_ = new QWidget(this);
    controlStrip_->setObjectName(QStringLiteral("serialControlStrip"));
    controlStrip_->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
    auto* controlLayout = new QVBoxLayout(controlStrip_);
    controlLayout->setContentsMargins(2, 2, 2, 2);
    controlLayout->setSpacing(2);

    dtrBtn_ = new QPushButton(controlStrip_);
    dtrBtn_->setObjectName(QStringLiteral("serialDtrBtn"));
    dtrBtn_->setCheckable(true);
    dtrBtn_->setFixedWidth(48);
    rtsBtn_ = new QPushButton(controlStrip_);
    rtsBtn_->setObjectName(QStringLiteral("serialRtsBtn"));
    rtsBtn_->setCheckable(true);
    rtsBtn_->setFixedWidth(48);
    controlLayout->addWidget(dtrBtn_);
    controlLayout->addWidget(rtsBtn_);
    topLayout->addWidget(controlStrip_, 0, Qt::AlignTop);
    mainLayout->addLayout(topLayout);

    // 2. Central & Bottom Body: Monitor + GenericInputWidget in Persistent QSplitter
    monitor_ = new widgets::ByteMonitorWidget(settingsService_, this);
    monitor_->setSettingsGroup(QStringLiteral("serial/traffic"));

    inputWidget_ = new widgets::GenericInputWidget(settingsService_, this);
    inputWidget_->setSettingsGroup(QStringLiteral("serial/input"));

    auto* splitter = ui::common::createVerticalSessionSplitter(
        this, monitor_, inputWidget_, settingsService_, QStringLiteral("serial/ui/splitterState"));
    splitter->setObjectName(QStringLiteral("serialBodySplitter"));
    mainLayout->addWidget(splitter, 1);

    setupConnections();
    applyThemeStyles();
    retranslateUi();
}

void SerialPage::setupConnections() {
    sessionCtrl_.setRole(application::ChannelRole::Serial);
    onSessionSnapshotChanged(sessionCtrl_.currentSnapshot());

    connect(connectionWidget_, &widgets::SerialConnectionWidget::connectClicked,
            this, &SerialPage::onConnectClicked);
    connect(connectionWidget_, &widgets::SerialConnectionWidget::disconnectClicked,
            this, &SerialPage::onDisconnectClicked);
    connect(connectionWidget_, &widgets::SerialConnectionWidget::flowControlChanged,
            this, [this](QSerialPort::FlowControl) {
        updateSerialControlLinesEnabled(sessionCtrl_.currentSnapshot().serialControlLinesEnabled);
    });

    connect(inputWidget_, &widgets::GenericInputWidget::sendRequested,
            this, [this](const QByteArray& data) { sessionCtrl_.write(data); });
    connect(monitor_, &widgets::ByteMonitorWidget::fillToSendRequested,
            inputWidget_, &widgets::GenericInputWidget::fillPayload);
    connect(monitor_, &widgets::ByteMonitorWidget::resendRequested,
            this, [this](const QByteArray& data) {
        if (sessionCtrl_.currentSnapshot().sendControlsEnabled) {
            sessionCtrl_.write(data);
        }
    });
    ui::common::bindCommonSessionSignals(
        this, sessionCtrl_, inputWidget_, monitor_, nullptr,
        [this]() {
            emit unexpectedDisconnectDetected();
            if (disconnectAlertHandler_) {
                disconnectAlertHandler_();
            }
        });

    connect(&sessionCtrl_, &application::ChannelSessionController::snapshotChanged,
            this, &SerialPage::onSessionSnapshotChanged);
    connect(&sessionCtrl_, &application::ChannelSessionController::errorOccurred,
            this, &SerialPage::onWorkerError);

    connect(dtrBtn_, &QPushButton::toggled, this, &SerialPage::onDtrToggled);
    connect(rtsBtn_, &QPushButton::toggled, this, &SerialPage::onRtsToggled);

    if (settingsService_) {
        const QSignalBlocker dtrBlocker(dtrBtn_);
        const QSignalBlocker rtsBlocker(rtsBtn_);
        dtrBtn_->setChecked(settingsService_->value(core::common::settings_keys::kSerialDtr).toBool());
        rtsBtn_->setChecked(settingsService_->value(core::common::settings_keys::kSerialRts).toBool());
    }
}

void SerialPage::onConnectClicked(const io::SerialConfig& config) {
    sessionCtrl_.openSerial(config);
}

void SerialPage::onDisconnectClicked() {
    sessionCtrl_.closeChannel();
}

void SerialPage::onWorkerStateChanged(io::ChannelState state, quint64 gen) {
    sessionCtrl_.onWorkerStateChanged(state, gen);
}

void SerialPage::onSessionSnapshotChanged(const application::SessionUiSnapshot& snap) {
    if (connectionWidget_) {
        connectionWidget_->applyChannelState(snap.state);
    }
    updateSerialControlLinesEnabled(snap.serialControlLinesEnabled);

    QString milestoneText;
    if (snap.stateChanged) {
        if (snap.state == io::ChannelState::Open && connectionWidget_) {
            milestoneText = tr("Connected: %1").arg(formatSerialMilestone(connectionWidget_->getConfig()));
        } else if (snap.state == io::ChannelState::Closed) {
            milestoneText = snap.stateText;
        }
    }
    ui::common::applyCommonSessionSnapshot(snap, inputWidget_, monitor_, milestoneText);

    if (snap.state == io::ChannelState::Open) {
        const bool dtr = dtrBtn_ && dtrBtn_->isChecked();
        sessionCtrl_.setDtr(dtr);
        const bool hwFlow = isHardwareFlowControl();
        const bool rts = !hwFlow && rtsBtn_ && rtsBtn_->isChecked();
        if (!hwFlow) {
            sessionCtrl_.setRts(rts);
        }
        emit serialControlLinesApplied(dtr, rts);
    }
}

void SerialPage::applyThemeStyles() {
    const QString successToggle = ui::common::theme_ui::checkableToggleStyleSheet(
        palette(), ui::common::theme_ui::ToggleTone::Success);
    if (dtrBtn_) {
        dtrBtn_->setStyleSheet(successToggle);
    }
    if (rtsBtn_) {
        rtsBtn_->setStyleSheet(successToggle);
    }
}

void SerialPage::updateSerialControlLinesEnabled(bool serialControlLinesEnabled) {
    const bool hwFlow = isHardwareFlowControl();
    if (dtrBtn_) {
        dtrBtn_->setEnabled(serialControlLinesEnabled);
    }
    if (rtsBtn_) {
        rtsBtn_->setEnabled(serialControlLinesEnabled && !hwFlow);
        rtsBtn_->setToolTip(hwFlow
            ? tr("RTS is managed automatically when Hardware Flow Control (RTS/CTS) is active")
            : tr("Request To Send (available while serial port is open)"));
    }
}

bool SerialPage::isHardwareFlowControl() const noexcept {
    return connectionWidget_
        && connectionWidget_->getConfig().flowControl == QSerialPort::HardwareControl;
}

void SerialPage::onDtrToggled(bool enabled) {
    if (settingsService_) {
        settingsService_->setValue(core::common::settings_keys::kSerialDtr, enabled);
    }
    sessionCtrl_.setDtr(enabled);
}

void SerialPage::onRtsToggled(bool enabled) {
    if (isHardwareFlowControl()) {
        return;
    }
    if (settingsService_) {
        settingsService_->setValue(core::common::settings_keys::kSerialRts, enabled);
    }
    sessionCtrl_.setRts(enabled);
}

void SerialPage::onWorkerError(const QString& deviceHint, io::ChannelErrorCode code, const QString& error) {
    ui::common::appendLocalizedChannelError(
        monitor_, static_cast<int>(code), error, deviceHint);
}

void SerialPage::retranslateUi() {
    if (dtrBtn_) {
        dtrBtn_->setText(QStringLiteral("DTR"));
        dtrBtn_->setToolTip(tr("Data Terminal Ready (available while serial port is open)"));
    }
    if (rtsBtn_) {
        rtsBtn_->setText(QStringLiteral("RTS"));
    }
    updateSerialControlLinesEnabled(sessionCtrl_.currentSnapshot().serialControlLinesEnabled);
}

void SerialPage::changeEvent(QEvent* event) {
    if (event->type() == QEvent::LanguageChange) {
        retranslateUi();
        sessionCtrl_.refreshSnapshot();
    } else if (event->type() == QEvent::PaletteChange) {
        applyThemeStyles();
    }
    QWidget::changeEvent(event);
}

} // namespace ui::views::serial
