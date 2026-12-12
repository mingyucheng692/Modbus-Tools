// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "MainWindow.h"
#include "Config.h"
#include "UpdateInteractionView.h"
#include "application/AppLifecycleCoordinator.h"
#include "application/AnalyzerLinkCoordinator.h"
#include "application/LanguageCoordinator.h"
#include "application/UpdateCoordinator.h"
#include "shell/NavigationController.h"
#include "shell/MainWindowPageBuilder.h"
#include "views/tools/UtilitiesView.h"
#include "views/modbus/ModbusPage.h"
#include "views/analyzer/FrameAnalyzerView.h"
#include "widgets/DisclaimerDialog.h"
#include "widgets/UpdateSettingsDialog.h"
#include "widgets/ModbusSettingsDialog.h"
#include "widgets/AboutDialog.h"
#include "common/CompactMenuBarStyle.h"
#include "common/SettingsKeys.h"
#include "common/ThemeController.h"
#include "common/ThemeUi.h"
#include "update/UpdateChecker.h"
#include "infra/config/ISettingsService.h"
#include "../core/update/UpdateManager.h"
#include "../core/common/SettingsController.h"
#include "../infra/logging/Logger.h"
#include "../infra/platform/PathResolver.h"
#include <QStackedWidget>
#include <QListWidget>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QMenuBar>
#include <QMenu>
#include <QAction>
#include <QActionGroup>
#include <QToolButton>
#include <QApplication>
#include <QEvent>
#include <QCloseEvent>
#include <QResizeEvent>
#include <QMessageBox>
#include <QProgressDialog>
#include <QPushButton>
#include <QPointer>
#include <QDir>
#include <QDesktopServices>
#include <QUrl>
#include <QStyle>
#include <vector>
#include <spdlog/spdlog.h>

namespace {
// Helper functions moved from MainWindow or kept for UI utility

class ParameterWheelBlocker : public QObject {
public:
    explicit ParameterWheelBlocker(QObject* parent = nullptr) : QObject(parent) {}
protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (event->type() == QEvent::Wheel) {
            if (watched->inherits("QAbstractSpinBox") || watched->inherits("QComboBox")) {
                event->ignore();
                return true;
            }
        }
        return QObject::eventFilter(watched, event);
    }
};
}

namespace ui {

MainWindow::MainWindow(infra::config::ISettingsService* settingsService,
                       common::ThemeController* themeController,
                       infra::platform::PathResolver& pathResolver,
                       QWidget *parent)
    : QMainWindow(parent),
      updateInteractionView_(std::make_unique<UpdateInteractionView>(this)),
      themeController_(themeController),
      settingsController_(std::make_unique<core::common::SettingsController>(settingsService)),
      updateChecker_(std::make_unique<core::update::UpdateChecker>()),
      updateManager_(std::make_unique<core::update::UpdateManager>(
          nullptr,
          std::unique_ptr<infra::platform::IPlatformProcessRunner>{},
          std::unique_ptr<core::update::PlatformUpdateInstallStrategy>{},
          &pathResolver)),
      analyzerLinkCoordinator_(std::make_unique<application::AnalyzerLinkCoordinator>()),
      languageCoordinator_(std::make_unique<application::LanguageCoordinator>(settingsController_.get())),
      updateCoordinator_(std::make_unique<application::UpdateCoordinator>(
          updateInteractionView_.get(),
          // Replaces the former IApplicationExitView* parameter.
          // Safe capture: updateCoordinator_ is a member destroyed before
          // the MainWindow base, so `this` outlives the callback holder.
          [this] { requestQuit(); },
          updateChecker_.get(),
          updateManager_.get(),
          settingsController_.get())),
      appLifecycleCoordinator_(std::make_unique<application::AppLifecycleCoordinator>(
          this,
          settingsController_.get(),
          languageCoordinator_.get(),
          updateCoordinator_.get())),
      settingsService_(settingsService),
      pathResolver_(pathResolver) {
    startupAccepted_ = appLifecycleCoordinator_->initialize();
}

MainWindow::~MainWindow() {
    SPDLOG_INFO("MainWindow: Destructor entry");
}

void MainWindow::initializeUi() {
    setWindowTitle(tr("Modbus Tools"));
    setMinimumSize(config::Ui::kMainWindowMinWidth, 
                   config::Ui::kMainWindowMinHeight);
    menuBarStyle_ = std::make_unique<common::CompactMenuBarStyle>(menuBar()->style()->name());
    menuBar()->setStyle(menuBarStyle_.get());
    resize(config::Ui::kMainWindowDefaultWidth,
           config::Ui::kMainWindowDefaultHeight);

    auto centralWidget = new QWidget(this);
    setCentralWidget(centralWidget);
    auto mainLayout = new QHBoxLayout(centralWidget);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    createNavigation();
    mainLayout->addWidget(navigationPane_);

    stackedWidget_ = new QStackedWidget(this);
    mainLayout->addWidget(stackedWidget_, 5);

    const MainWindowPages pages = buildMainWindowPages(settingsService_,
                                                        stackedWidget_, this);
    modbusView_ = pages.modbusView;
    frameAnalyzer_ = pages.frameAnalyzer;
    if (analyzerLinkCoordinator_) {
        analyzerLinkCoordinator_->bind(modbusView_, frameAnalyzer_);
    }
    if (modbusView_) {
        modbusView_->setSettingsController(settingsController_.get());
        connect(modbusView_, &views::modbus::ModbusPage::addressBaseChanged,
                this, &MainWindow::applyAddressBaseToViews);
    }
    applyAddressBaseToViews(settingsController_->addressBase());

    if (frameAnalyzer_ && modbusView_) {
        modbusView_->setMetadataMap(frameAnalyzer_->metadataSnapshot());
        connect(frameAnalyzer_, &views::analyzer::FrameAnalyzerView::metadataSnapshotChanged,
                modbusView_, &views::modbus::ModbusPage::setMetadataMap);
    }

    if (modbusView_) {
        connect(modbusView_, &views::modbus::ModbusPage::inspectInAnalyzerRequested,
                this, [this](const QString& hex) {
                    if (analyzerLinkCoordinator_ && analyzerLinkCoordinator_->isLive()) {
                        analyzerLinkCoordinator_->pauseLiveLink();
                    }
                    if (frameAnalyzer_) {
                        frameAnalyzer_->loadAndParseHex(hex);
                    }
                    navigateTo(MainPage::FrameAnalyzer);
                });
    }

    if (pages.utilities) {
        connect(pages.utilities, &views::tools::UtilitiesView::inspectInAnalyzerRequested,
                this, [this](const QString& hex) {
                    if (frameAnalyzer_) {
                        frameAnalyzer_->loadAndParseHex(hex);
                    }
                    navigateTo(MainPage::FrameAnalyzer);
                });
    }

    if (navigationController_) {
        navigationController_->bindToStack(stackedWidget_,
                                           std::vector<int>(pages.pageIndexByNavigationRow.begin(),
                                                            pages.pageIndexByNavigationRow.end()));
    }

    setupLanguageMenu();
    setupSettingsMenu();
    setupAboutMenu();
    setupThemeToggle();

    updateInteractionView_->setUpdateCheckAction(checkUpdatesAction_);
    updateInteractionView_->setAboutMenu(aboutMenu_);

    parameterWheelBlocker_ = new ParameterWheelBlocker(this);
    qApp->installEventFilter(parameterWheelBlocker_);
    
    updateThemeUi();
}

void MainWindow::createNavigation() {
    navigationPane_ = new QWidget(this);
    auto paneLayout = new QVBoxLayout(navigationPane_);
    paneLayout->setContentsMargins(0, 0, 0, 0);
    paneLayout->setSpacing(0);

    navigationToggleButton_ = new QToolButton(navigationPane_);
    navigationToggleButton_->setObjectName(QStringLiteral("navigationToggleButton"));
    navigationToggleButton_->setToolButtonStyle(Qt::ToolButtonTextOnly);
    navigationToggleButton_->setFixedHeight(28);
    paneLayout->addWidget(navigationToggleButton_);

    navigationList_ = new QListWidget(navigationPane_);
    navigationList_->setIconSize(QSize(24, 24));
    paneLayout->addWidget(navigationList_);

    navigationController_ = std::make_unique<shell::NavigationController>(navigationList_, navigationPane_, navigationToggleButton_);
    navigationController_->initialize(
        {tr("Modbus"), tr("Network"), tr("Serial"), tr("Analyzer"), tr("Utilities")});
    navigationController_->setNavigationToolTips(
        {tr("Modbus"), tr("Network"), tr("Serial"), tr("Modbus Frame Analyzer"), tr("Utilities")});

    common::theme_ui::applyNavigationTheme(navigationList_->palette(), navigationPane_, navigationToggleButton_, navigationList_);
    auto invoke = [this](auto fn, auto&&... args) {
        if (appLifecycleCoordinator_) {
            (appLifecycleCoordinator_.get()->*fn)(std::forward<decltype(args)>(args)...);
        }
    };
    connect(navigationToggleButton_, &QToolButton::clicked, this, [invoke]() {
        invoke(&application::AppLifecycleCoordinator::onNavigationToggleRequested);
    });
}

void MainWindow::navigateTo(MainPage page) {
    const int row = static_cast<int>(page);
    if (navigationList_ && row >= 0 && row < navigationList_->count()) {
        navigationList_->setCurrentRow(row);
    }
}

void MainWindow::setNavigationCollapsed(bool collapsed) {
    if (navigationController_) {
        navigationController_->setCollapsed(collapsed);
    }
}

bool MainWindow::isNavigationCollapsed() const {
    return navigationController_ && navigationController_->isCollapsed();
}

void MainWindow::restoreWindowGeometry(const QByteArray& geometry) {
    if (!geometry.isEmpty()) {
        restoreGeometry(geometry);
    }
}

void MainWindow::restoreWindowState(const QByteArray& state) {
    if (!state.isEmpty()) {
        restoreState(state);
    }
}

QByteArray MainWindow::saveWindowGeometry() const {
    return saveGeometry();
}

QByteArray MainWindow::saveWindowState() const {
    return saveState();
}

void MainWindow::applyModbusSettings(int timeoutMs, int retries, int retryIntervalMs) {
    applyModbusSettingsToViews(timeoutMs, retries, retryIntervalMs);
}

void MainWindow::setupSettingsMenu() {
    settingsMenu_ = menuBar()->addMenu(tr("Settings"));
    modbusSettingsAction_ = settingsMenu_->addAction(tr("Modbus Settings"), this, [this]() {
        openModbusSettingsDialog();
    });
    updateSettingsAction_ = settingsMenu_->addAction(tr("Update Settings"), this, [this]() {
        openUpdateSettingsDialog();
    });
    settingsMenu_->addSeparator();
    openLogFolderAction_ = settingsMenu_->addAction(tr("Open Log Folder"), this, [this]() {
        const QString logDir = pathResolver_.resolveLogDir();
        QDesktopServices::openUrl(QUrl::fromLocalFile(logDir));
    });
}

void MainWindow::setupLanguageMenu() {
    languageMenu_ = menuBar()->addMenu(tr("Language"));
    languageActionGroup_ = new QActionGroup(this);
    languageActionGroup_->setExclusive(true);

    auto addLang = [this](const QString& text, const QString& code) {
        auto* action = languageMenu_->addAction(text);
        action->setCheckable(true);
        action->setData(code);
        languageActionGroup_->addAction(action);
        if (code == QLatin1String(config::App::kLocaleEn)) langEnAction_ = action;
        else if (code == QLatin1String(config::App::kLocaleZhCn)) langZhCnAction_ = action;
        else if (code == QLatin1String(config::App::kLocaleZhTw)) langZhTwAction_ = action;
    };

    addLang(tr("English (US)"), config::App::kLocaleEn);
    addLang(tr("简体中文"), config::App::kLocaleZhCn);
    addLang(tr("繁體中文"), config::App::kLocaleZhTw);

    auto invoke = [this](auto fn, auto&&... args) {
        if (appLifecycleCoordinator_) {
            (appLifecycleCoordinator_.get()->*fn)(std::forward<decltype(args)>(args)...);
        }
    };
    connect(languageActionGroup_, &QActionGroup::triggered, this, [invoke](QAction* action) {
        invoke(&application::AppLifecycleCoordinator::onLanguageSelected, action->data().toString());
    });
}

void MainWindow::setupAboutMenu() {
    aboutMenu_ = menuBar()->addMenu(tr("About"));
    auto invoke = [this](auto fn, auto&&... args) {
        if (appLifecycleCoordinator_) {
            (appLifecycleCoordinator_.get()->*fn)(std::forward<decltype(args)>(args)...);
        }
    };
    checkUpdatesAction_ = aboutMenu_->addAction(tr("Check for Updates"), this, [invoke]() {
        invoke(&application::AppLifecycleCoordinator::onCheckForUpdatesRequested);
    });
    aboutMenu_->addSeparator();
    aboutAction_ = aboutMenu_->addAction(tr("About"), this, [this]() {
        openAboutDialog();
    });
}

void MainWindow::setupThemeToggle() {
    themeToggleButton_ = new QToolButton(menuBar());
    themeToggleButton_->setAutoRaise(true);
    themeToggleButton_->setFixedSize(28, 28);
    menuBar()->setCornerWidget(themeToggleButton_, Qt::TopRightCorner);
    connect(themeToggleButton_, &QToolButton::clicked, themeController_, &common::ThemeController::cycleMode);
    connect(themeController_, &common::ThemeController::themeChanged, this, &MainWindow::updateThemeUi);
}

void MainWindow::updateThemeUi() {
    common::theme_ui::applyNavigationTheme(palette(), navigationPane_, navigationToggleButton_, navigationList_);
    if (navigationController_) {
        navigationController_->refreshIcons(palette());
    }
    updateThemeToggleUi();
}

void MainWindow::updateThemeToggleUi() {
    if (!themeToggleButton_) return;
    common::theme_ui::applyThemeToggleAppearance(themeToggleButton_->palette(), menuBar(), style(), themeToggleButton_, themeController_->currentMode());
    QString tooltip = (themeController_->currentMode() == common::Theme::Mode::Auto) ? tr("Theme: Auto") : 
                      (themeController_->currentMode() == common::Theme::Mode::Light) ? tr("Theme: Light") : tr("Theme: Dark");
    themeToggleButton_->setToolTip(tooltip);
}

void MainWindow::applyModbusSettingsToViews(int timeoutMs, int retries, int retryIntervalMs) {
    if (modbusView_) modbusView_->updateModbusSettings(timeoutMs, retries, retryIntervalMs);
}

void MainWindow::applyAddressBaseToViews(::modbus::address::AddressBase base) {
    if (modbusView_) {
        modbusView_->updateAddressBase(base);
    }
    if (frameAnalyzer_) {
        frameAnalyzer_->updateAddressBase(base);
    }
}

void MainWindow::openModbusSettingsDialog() {
    int t, r, i; bool e;
    settingsController_->loadModbusSettings(t, r, i, e);
    const auto currentLevel = logging::GetLogLevel();
    const int currentLogLevel = static_cast<int>(currentLevel);
    const int currentAddrBase = static_cast<int>(settingsController_->addressBase());
    widgets::ModbusSettingsDialog::Settings current{t, r, i, e, currentLogLevel, currentAddrBase};

    widgets::ModbusSettingsDialog dialog(current, this);
    if (dialog.exec() == QDialog::Accepted) {
        auto s = dialog.settings();
        settingsController_->setModbusSettings(s.timeoutMs, s.retries, s.retryIntervalMs, s.retryEnabled);
        applyModbusSettingsToViews(s.timeoutMs, s.retryEnabled ? s.retries : 0, s.retryIntervalMs);
        const auto newLevel = static_cast<spdlog::level::level_enum>(s.logLevel);
        logging::SetLogLevel(newLevel);
        settingsController_->setLogLevel(s.logLevel);
        const auto newAddrBase = static_cast<::modbus::address::AddressBase>(s.addressBase);
        settingsController_->setAddressBase(newAddrBase);
        applyAddressBaseToViews(newAddrBase);
    }
}

void MainWindow::openUpdateSettingsDialog() {
    widgets::UpdateSettingsDialog dialog(settingsController_->updateCheckFrequency(), this);
    if (dialog.exec() == QDialog::Accepted) {
        settingsController_->setUpdateCheckFrequency(dialog.selectedFrequency());
    }
}

void MainWindow::openAboutDialog() {
    widgets::AboutDialog dialog(this);
    dialog.exec();
}

application::DisclaimerResult MainWindow::showDisclaimerDialog() {
    widgets::DisclaimerDialog dialog(this, widgets::DisclaimerDialog::Mode::FirstLaunch);
    const bool accepted = (dialog.exec() == QDialog::Accepted);
    return {accepted, accepted ? dialog.chosenLocale() : std::nullopt};
}

void MainWindow::requestQuit() {
    qApp->quit();
}

void MainWindow::retranslateUi(const QString& effectiveLocale) {
    effectiveLocale_ = effectiveLocale;
    setWindowTitle(tr("Modbus Tools"));
    const QStringList titles = {
        tr("Modbus"),
        tr("Network"),
        tr("Serial"),
        tr("Analyzer"),
        tr("Utilities")
    };
    const QStringList toolTips = {
        tr("Modbus"),
        tr("Network"),
        tr("Serial"),
        tr("Modbus Frame Analyzer"),
        tr("Utilities")
    };
    if (navigationController_) {
        navigationController_->retranslateUi(titles, tr("Expand Navigation"), tr("Collapse Navigation"));
        navigationController_->setNavigationToolTips(toolTips);
    }
    if (languageMenu_) languageMenu_->setTitle(tr("Language"));
    if (settingsMenu_) settingsMenu_->setTitle(tr("Settings"));
    if (aboutMenu_) aboutMenu_->setTitle(tr("About"));
    if (modbusSettingsAction_) modbusSettingsAction_->setText(tr("Modbus Settings"));
    if (updateSettingsAction_) updateSettingsAction_->setText(tr("Update Settings"));
    if (openLogFolderAction_) openLogFolderAction_->setText(tr("Open Log Folder"));
    if (checkUpdatesAction_) checkUpdatesAction_->setText(tr("Check for Updates"));
    if (aboutAction_) aboutAction_->setText(tr("About"));
    
    if (langEnAction_) langEnAction_->setText(tr("English (US)"));
    if (langZhCnAction_) langZhCnAction_->setText(tr("简体中文"));
    if (langZhTwAction_) langZhTwAction_->setText(tr("繁體中文"));
    
    if (langEnAction_) langEnAction_->setChecked(effectiveLocale_ == config::App::kLocaleEn);
    if (langZhCnAction_) langZhCnAction_->setChecked(effectiveLocale_ == config::App::kLocaleZhCn);
    if (langZhTwAction_) langZhTwAction_->setChecked(effectiveLocale_ == config::App::kLocaleZhTw);

    updateThemeToggleUi();

    if (updateCoordinator_) {
        updateCoordinator_->refreshIndicators();
    }
}

void MainWindow::changeEvent(QEvent* event) {
    if (event->type() == QEvent::LanguageChange) retranslateUi(effectiveLocale_);
    else if (event->type() == QEvent::PaletteChange) updateThemeUi();
    QMainWindow::changeEvent(event);
}

void MainWindow::closeEvent(QCloseEvent* event) {
    if (appLifecycleCoordinator_) {
        appLifecycleCoordinator_->onCloseRequested();
    }
    QMainWindow::closeEvent(event);
}

void MainWindow::resizeEvent(QResizeEvent* event) {
    QMainWindow::resizeEvent(event);
}

} // namespace ui
