// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include "application/IMainWindowView.h"
#include "application/UpdateCoordinator.h"
#include "modbus/base/ModbusAddressMapping.h"
#include <QMainWindow>
#include <memory>

namespace infra::platform { class PathResolver; }
namespace infra::config { class ISettingsService; }

class QCloseEvent;
class QEvent;
class QFrame;
class QListWidget;
class QObject;
class QResizeEvent;
class QStackedWidget;
class QToolButton;
class QWidget;

namespace core::common { class SettingsController; }
namespace core::update { class UpdateChecker; class UpdateManager; }

namespace ui {
enum class MainPage : std::size_t;
namespace views::modbus { class ModbusPage; }
namespace views::analyzer { class FrameAnalyzerView; }
namespace views::tools { class UtilitiesView; }
namespace views::settings { class SettingsPage; }
namespace common { class ThemeController; }
namespace shell { class NavigationController; }
namespace application { class AnalyzerLinkCoordinator; }
namespace application { class LanguageCoordinator; }
namespace application { class AppLifecycleCoordinator; }

// Role: Application top-level composition root implementing IMainWindowView and IUpdateInteractionView.
// Thread-safety: Single-threaded; bound to the GUI thread.
// Ownership: Owns coordinators via unique_ptr and child QWidgets via Qt parent-child hierarchy.
class MainWindow : public QMainWindow,
                   public application::IMainWindowView,
                   public application::IUpdateInteractionView {
    Q_OBJECT

public:
    explicit MainWindow(infra::config::ISettingsService* settingsService,
                        common::ThemeController* themeController,
                        infra::platform::PathResolver& pathResolver,
                        QWidget* parent = nullptr);
    ~MainWindow() override;
    [[nodiscard]] bool isStartupAccepted() const noexcept { return startupAccepted_; }
    void setNavigationCollapsed(bool collapsed) override;
    [[nodiscard]] bool isNavigationCollapsed() const override;

private:
    // IMainWindowView
    void initializeUi() override;
    void restoreWindowGeometry(const QByteArray& geometry) override;
    void restoreWindowState(const QByteArray& state) override;
    [[nodiscard]] QByteArray saveWindowGeometry() const override;
    [[nodiscard]] QByteArray saveWindowState() const override;
    void applyModbusSettings(int timeoutMs, int retries, int retryIntervalMs) override;
    [[nodiscard]] application::DisclaimerResult showDisclaimerDialog() override;
    void requestQuit() override;
    void retranslateUi(const QString& effectiveLocale) override;

    // IUpdateInteractionView
    void setUpdateIndicatorVisible(bool visible) override;
    void setUpdateState(const application::UpdateInlineState& state) override;

    // UI Setup
    void createNavigation();
    void createSidebarBottomAnchors(QWidget* parentPane);
    void setupSettingsPage();
    void connectSettingsPageSignals();
    void syncSettingsPageFromController();
    void navigateTo(MainPage page);
    void updateThemeUi();
    void updateThemeToggleUi();

    // Logic Bridge / Delegation
    void applyModbusSettingsToViews(int timeoutMs, int retries, int retryIntervalMs);
    void applyAddressBaseToViews(::modbus::address::AddressBase base);
    void changeEvent(QEvent* event) override;
    void closeEvent(QCloseEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

    // UI Components
    QListWidget* navigationList_ = nullptr;
    QWidget* navigationPane_ = nullptr;
    QFrame* navigationDivider_ = nullptr;
    QToolButton* navigationToggleButton_ = nullptr;
    QToolButton* themeToggleButton_ = nullptr;
    QToolButton* settingsButton_ = nullptr;
    QStackedWidget* stackedWidget_ = nullptr;
    views::modbus::ModbusPage* modbusView_ = nullptr;
    views::analyzer::FrameAnalyzerView* frameAnalyzer_ = nullptr;
    views::tools::UtilitiesView* utilitiesView_ = nullptr;
    views::settings::SettingsPage* settingsPage_ = nullptr;
    int settingsPageIndex_ = -1;

    // Services and Controllers
    common::ThemeController* themeController_ = nullptr;
    std::unique_ptr<shell::NavigationController> navigationController_;
    std::unique_ptr<core::common::SettingsController> settingsController_;
    std::unique_ptr<core::update::UpdateChecker> updateChecker_;
    std::unique_ptr<core::update::UpdateManager> updateManager_;
    std::unique_ptr<application::AnalyzerLinkCoordinator> analyzerLinkCoordinator_;
    std::unique_ptr<application::LanguageCoordinator> languageCoordinator_;
    std::unique_ptr<application::UpdateCoordinator> updateCoordinator_;
    std::unique_ptr<application::AppLifecycleCoordinator> appLifecycleCoordinator_;
    infra::config::ISettingsService* settingsService_ = nullptr;
    infra::platform::PathResolver& pathResolver_;

    // Local State
    QString effectiveLocale_ = QStringLiteral("en_US");
    bool updateIndicatorVisible_ = false;
    application::UpdateInlineState lastUpdateState_;
    QObject* parameterWheelBlocker_ = nullptr;
    bool startupAccepted_ = true;
};

} // namespace ui
