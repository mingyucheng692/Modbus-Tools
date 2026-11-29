// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "ChannelSessionViewBinding.h"
#include "../application/ChannelSessionController.h"
#include "../widgets/ByteMonitorWidget.h"
#include "../widgets/GenericInputWidget.h"
#include <QObject>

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

void applyCommonSessionSnapshot(
    const application::SessionUiSnapshot& snap,
    widgets::GenericInputWidget* inputWidget,
    widgets::ByteMonitorWidget* monitor,
    const QString& stateChangedText) {
    if (inputWidget) {
        inputWidget->setSendControlsEnabled(snap.sendControlsEnabled, snap.sendDisabledTooltip);
    }
    if (snap.stateChanged && monitor) {
        monitor->appendInfo(stateChangedText);
    }
}

void appendLocalizedChannelError(
    widgets::ByteMonitorWidget* monitor,
    const QString& errorLineFormat,
    int codeValue,
    const QString& detail) {
    if (!monitor) {
        return;
    }
    const QString localized = application::ChannelSessionController::formatChannelError(
        static_cast<io::ChannelErrorCode>(codeValue), detail);
    monitor->appendError(errorLineFormat.arg(localized));
}

} // namespace ui::common
