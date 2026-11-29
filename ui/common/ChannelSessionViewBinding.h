// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include <QByteArray>
#include <QString>
#include <functional>

class QObject;
class QSplitter;
class QWidget;

namespace infra::config {
class ISettingsService;
}

namespace ui::application {
class ChannelSessionController;
enum class SendGuardReason;
struct SessionUiSnapshot;
}

namespace ui::widgets {
class ByteMonitorWidget;
class GenericInputWidget;
}

namespace ui::common {

// Binds shared auto-send, traffic/error logging, and unexpected-disconnect
// forwarding between a ChannelSessionController and page-level widgets.
void bindCommonSessionSignals(
    QObject* owner,
    application::ChannelSessionController& sessionCtrl,
    widgets::GenericInputWidget* inputWidget,
    widgets::ByteMonitorWidget* monitor,
    std::function<void(const QByteArray&)> sendAction,
    std::function<void()> onUnexpectedDisconnect);

// Maps strongly-typed send guard enum values to localized UI text.
[[nodiscard]] QString formatSendGuardReason(application::SendGuardReason reason);

// Projects shared send-control enablement and state-change info logs onto widgets.
void applyCommonSessionSnapshot(
    const application::SessionUiSnapshot& snap,
    widgets::GenericInputWidget* inputWidget,
    widgets::ByteMonitorWidget* monitor,
    const QString& stateChangedText);

// Formats and appends a localized channel error message to the byte monitor.
void appendLocalizedChannelError(
    widgets::ByteMonitorWidget* monitor,
    int codeValue,
    const QString& detail,
    const QString& deviceHint = {});

// Creates a non-collapsible vertical QSplitter and persists its geometry state.
[[nodiscard]] QSplitter* createVerticalSessionSplitter(
    QWidget* parent,
    QWidget* topWidget,
    QWidget* bottomWidget,
    infra::config::ISettingsService* settingsService,
    const QString& settingsKey);

// Restores and persists a QSplitter's state when moved.
void bindSplitterPersistence(
    QSplitter* splitter,
    infra::config::ISettingsService* settingsService,
    const QString& settingsKey,
    const QList<int>& defaultSizes);

} // namespace ui::common
