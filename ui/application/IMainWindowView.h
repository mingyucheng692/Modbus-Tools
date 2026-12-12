// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include <QByteArray>
#include <QString>
#include <optional>

namespace ui::application {

struct DisclaimerResult {
    bool accepted = false;
    std::optional<QString> chosenLocale;
};

class IMainWindowView {
public:
    virtual ~IMainWindowView() = default;

    virtual void initializeUi() = 0;
    virtual void setNavigationCollapsed(bool collapsed) = 0;
    [[nodiscard]] virtual bool isNavigationCollapsed() const = 0;
    virtual void restoreWindowGeometry(const QByteArray& geometry) = 0;
    virtual void restoreWindowState(const QByteArray& state) = 0;
    [[nodiscard]] virtual QByteArray saveWindowGeometry() const = 0;
    [[nodiscard]] virtual QByteArray saveWindowState() const = 0;
    virtual void applyModbusSettings(int timeoutMs, int retries, int retryIntervalMs) = 0;
    [[nodiscard]] virtual DisclaimerResult showDisclaimerDialog() = 0;
    virtual void retranslateUi(const QString& effectiveLocale) = 0;
    /// Invoked when the application must exit cleanly (e.g., before launching updater).
    virtual void requestQuit() = 0;
};

} // namespace ui::application
