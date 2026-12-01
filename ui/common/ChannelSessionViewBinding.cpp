// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "ChannelSessionViewBinding.h"
#include "../application/ChannelSessionController.h"
#include "../widgets/ByteMonitorWidget.h"
#include "../widgets/GenericInputWidget.h"
#include "infra/config/ISettingsService.h"
#include <QCoreApplication>
#include <QObject>
#include <QSplitter>

namespace ui::common {

void bindCommonSessionSignals(
    QObject* owner,
    application::ChannelSessionController& sessionCtrl,
    widgets::GenericInputWidget* inputWidget,
    widgets::ByteMonitorWidget* monitor,
    std::function<void(const QByteArray&)> sendAction,
    std::function<void()> onUnexpectedDisconnect) {
    if (!owner) {
        return;
    }

    if (inputWidget) {
        QObject::connect(inputWidget, &widgets::GenericInputWidget::autoSendToggled,
                         owner, [&sessionCtrl, inputWidget, sendAction = std::move(sendAction)](
                                    bool checked, int intervalMs) {
            sessionCtrl.setAutoSend(
                checked,
                intervalMs,
                [inputWidget]() { return inputWidget->getData(); },
                sendAction);
        });
        QObject::connect(inputWidget, &widgets::GenericInputWidget::autoSendIntervalChanged,
                         owner, [&sessionCtrl](int intervalMs) {
            sessionCtrl.setAutoSendInterval(intervalMs);
        });
        QObject::connect(&sessionCtrl, &application::ChannelSessionController::autoSendStateChanged,
                         inputWidget, &widgets::GenericInputWidget::setAutoSendEnabled);
    }

    if (monitor) {
        QObject::connect(&sessionCtrl, &application::ChannelSessionController::trafficOccurred,
                         monitor, &widgets::ByteMonitorWidget::appendMessage);
    }

    QObject::connect(&sessionCtrl, &application::ChannelSessionController::unexpectedDisconnectDetected,
                     owner, [onUnexpectedDisconnect = std::move(onUnexpectedDisconnect)]() {
        if (onUnexpectedDisconnect) {
            onUnexpectedDisconnect();
        }
    });
}

QString formatSendGuardReason(application::SendGuardReason reason) {
    using Reason = application::SendGuardReason;
    switch (reason) {
    case Reason::None:
        return {};
    case Reason::Disconnected:
        return QCoreApplication::translate("ui::common::ChannelSessionViewBinding", "Connect first to send data");
    case Reason::Connecting:
        return QCoreApplication::translate("ui::common::ChannelSessionViewBinding", "Connecting...");
    case Reason::Disconnecting:
        return QCoreApplication::translate("ui::common::ChannelSessionViewBinding", "Disconnecting...");
    case Reason::NoClientSelected:
        return QCoreApplication::translate("ui::common::ChannelSessionViewBinding", "Select at least one client");
    case Reason::NoConnectedClients:
        return QCoreApplication::translate("ui::common::ChannelSessionViewBinding", "No connected clients");
    case Reason::MissingUdpRemote:
        return QCoreApplication::translate("ui::common::ChannelSessionViewBinding", "Set Remote peer");
    case Reason::InvalidUdpRemote:
        return QCoreApplication::translate("ui::common::ChannelSessionViewBinding", "Invalid Remote peer");
    }
    return {};
}

void applyCommonSessionSnapshot(
    const application::SessionUiSnapshot& snap,
    widgets::GenericInputWidget* inputWidget,
    widgets::ByteMonitorWidget* monitor,
    const QString& stateChangedText) {
    if (inputWidget) {
        QString disabledReason;
        if (!snap.sendControlsEnabled) {
            disabledReason = formatSendGuardReason(snap.sendGuardReason);
            if (disabledReason.isEmpty()) {
                disabledReason = snap.sendDisabledTooltip;
            }
        }
        inputWidget->setSendControlsEnabled(snap.sendControlsEnabled, disabledReason);
    }
    if (snap.stateChanged && !stateChangedText.isEmpty() && monitor) {
        monitor->appendInfo(stateChangedText);
    }
}

void appendLocalizedChannelError(
    widgets::ByteMonitorWidget* monitor,
    int codeValue,
    const QString& detail,
    const QString& deviceHint) {
    if (!monitor) {
        return;
    }
    const QString localized = application::ChannelSessionController::formatChannelError(
        static_cast<io::ChannelErrorCode>(codeValue), detail);
    if (deviceHint.trimmed().isEmpty()) {
        monitor->appendError(QCoreApplication::translate("ui::common::ChannelSessionViewBinding", "Error: %1").arg(localized));
        return;
    }
    monitor->appendError(
        QCoreApplication::translate("ui::common::ChannelSessionViewBinding", "[%1] Error: %2").arg(deviceHint.trimmed(), localized));
}

void bindSplitterPersistence(
    QSplitter* splitter,
    infra::config::ISettingsService* settingsService,
    const QString& settingsKey,
    const QList<int>& defaultSizes) {
    if (!splitter) {
        return;
    }
    const QByteArray savedState = (settingsService && !settingsKey.isEmpty())
        ? settingsService->value(settingsKey).toByteArray()
        : QByteArray();
    if (!savedState.isEmpty()) {
        splitter->restoreState(savedState);
    } else if (!defaultSizes.isEmpty()) {
        splitter->setSizes(defaultSizes);
    }
    if (settingsService && !settingsKey.isEmpty()) {
        QObject::connect(splitter, &QSplitter::splitterMoved, splitter,
                         [splitter, settingsService, settingsKey](int, int) {
            settingsService->setValue(settingsKey, splitter->saveState());
        });
    }
}

QSplitter* createVerticalSessionSplitter(
    QWidget* parent,
    QWidget* topWidget,
    QWidget* bottomWidget,
    infra::config::ISettingsService* settingsService,
    const QString& settingsKey) {
    auto* splitter = new QSplitter(Qt::Vertical, parent);
    splitter->setChildrenCollapsible(false);
    splitter->setHandleWidth(4);
    if (topWidget) {
        splitter->addWidget(topWidget);
    }
    if (bottomWidget) {
        splitter->addWidget(bottomWidget);
    }
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 0);
    bindSplitterPersistence(splitter, settingsService, settingsKey, {260, 96});
    return splitter;
}

} // namespace ui::common
