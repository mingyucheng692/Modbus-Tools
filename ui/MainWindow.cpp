// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "MainWindow.h"

#include "Config.h"
#include "application/AnalyzerLinkCoordinator.h"
#include "application/AppLifecycleCoordinator.h"
#include "application/LanguageCoordinator.h"
#include "application/UpdateCoordinator.h"
#include "common/ThemeController.h"
#include "common/ThemeUi.h"
#include "infra/config/ISettingsService.h"
#include "shell/MainWindowPageBuilder.h"
#include "shell/NavigationController.h"
#include "update/UpdateChecker.h"
#include "views/analyzer/FrameAnalyzerView.h"
#include "views/modbus/ModbusPage.h"
#include "views/settings/SettingsPage.h"
#include "views/tools/UtilitiesView.h"
#include "widgets/DisclaimerDialog.h"
#include "../core/common/SettingsController.h"
#include "../core/update/UpdateManager.h"
#include "../infra/logging/Logger.h"
#include "../infra/platform/PathResolver.h"

#include <QAbstractScrollArea>
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QLabel>
#include <QListWidget>
#include <QResizeEvent>
#include <QStackedWidget>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <spdlog/spdlog.h>
#include <vector>

namespace {

class ParameterWheelBlocker final : public QObject {
public:
    explicit ParameterWheelBlocker(QObject* parent = nullptr) : QObject(parent) {}

protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (event->type() == QEvent::Wheel &&
            (watched->inherits("QAbstractSpinBox") || watched->inherits("QComboBox"))) {
            if (auto* widget = qobject_cast<QWidget*>(watched)) {
                for (QWidget* p = widget->parentWidget(); p != nullptr; p = p->parentWidget()) {
                    if (auto* scroll = qobject_cast<QAbstractScrollArea*>(p)) {
                        QCoreApplication::sendEvent(scroll->viewport(), event);
                        return true;
                    }
                }
            }
            event->ignore();
            return true;
        }
        return QObject::eventFilter(watched, event);
    }
};

} // namespace

namespace ui {

MainWindow::MainWindow(infra::config::ISettingsService* settingsService,
                       common::ThemeController* themeController,
                       infra::platform::PathResolver& pathResolver,
                       QWidget* parent)
    : QMainWindow(parent),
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
          this,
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
    setMinimumSize(config::Ui::kMainWindowMinWidth, config::Ui::kMainWindowMinHeight);
    resize(config::Ui::kMainWindowDefaultWidth, config::Ui::kMainWindowDefaultHeight);

    auto* centralWidget = new QWidget(this);
    setCentralWidget(centralWidget);
    auto* mainLayout = new QHBoxLayout(centralWidget);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    createNavigation();
    mainLayout->addWidget(navigationPane_);

    navigationDivider_ = new QFrame(centralWidget);
    navigationDivider_->setObjectName(QStringLiteral("navigationPaneDivider"));
    navigationDivider_->setFrameShape(QFrame::VLine);
    navigationDivider_->setFrameShadow(QFrame::Plain);
    navigationDivider_->setFixedWidth(config::Ui::kSidebarBorderWidthPx);
    mainLayout->addWidget(navigationDivider_);

    stackedWidget_ = new QStackedWidget(this);
    mainLayout->addWidget(stackedWidget_, 5);

    const MainWindowPages pages = buildMainWindowPages(settingsService_, stackedWidget_, this);
    modbusView_ = pages.modbusView;
    frameAnalyzer_ = pages.frameAnalyzer;
    utilitiesView_ = pages.utilities;
    if (analyzerLinkCoordinator_) {
        analyzerLinkCoordinator_->bind(modbusView_, frameAnalyzer_);
    }
    if (modbusView_) {
        modbusView_->setSettingsController(settingsController_.get());
        connect(modbusView_, &views::modbus::ModbusPage::addressBaseChanged,
                this, &MainWindow::applyAddressBaseToViews);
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
    if (frameAnalyzer_ && modbusView_) {
        modbusView_->setMetadataMap(frameAnalyzer_->metadataSnapshot());
        connect(frameAnalyzer_, &views::analyzer::FrameAnalyzerView::metadataSnapshotChanged,
                modbusView_, &views::modbus::ModbusPage::setMetadataMap);
    }
    if (utilitiesView_) {
        connect(utilitiesView_, &views::tools::UtilitiesView::inspectInAnalyzerRequested,
                this, [this](const QString& hex) {
                    if (frameAnalyzer_) {
                        frameAnalyzer_->loadAndParseHex(hex);
                    }
                    navigateTo(MainPage::FrameAnalyzer);
                });
        connect(utilitiesView_, &views::tools::UtilitiesView::addressBaseChanged,
                this, [this](::modbus::address::AddressBase base) {
                    settingsController_->setAddressBase(base);
                    applyAddressBaseToViews(base);
                });
    }

    setupSettingsPage();
    if (navigationController_) {
        navigationController_->bindToStack(stackedWidget_,
                                           std::vector<int>(pages.pageIndexByNavigationRow.begin(),
                                                            pages.pageIndexByNavigationRow.end()));
        navigationController_->bindBottomAnchors(themeToggleButton_, settingsButton_, settingsPageIndex_);
    }
    applyAddressBaseToViews(settingsController_->addressBase());

    connect(themeController_, &common::ThemeController::themeChanged, this, &MainWindow::updateThemeUi);
    parameterWheelBlocker_ = new ParameterWheelBlocker(this);
    qApp->installEventFilter(parameterWheelBlocker_);

    updateThemeUi();
    setUpdateIndicatorVisible(updateIndicatorVisible_);
    setUpdateState(lastUpdateState_);
}

void MainWindow::createNavigation() {
    navigationPane_ = new QWidget(this);
    auto* paneLayout = new QVBoxLayout(navigationPane_);
    paneLayout->setContentsMargins(0, 0, 0, 0);
    paneLayout->setSpacing(0);

    auto* headerContainer = new QWidget(navigationPane_);
    auto* headerLayout = new QHBoxLayout(headerContainer);
    headerLayout->setContentsMargins(4, 6, 4, 2);
    headerLayout->setSpacing(0);

    navigationToggleButton_ = new QToolButton(headerContainer);
    navigationToggleButton_->setObjectName(QStringLiteral("navigationToggleButton"));
    navigationToggleButton_->setToolButtonStyle(Qt::ToolButtonIconOnly);
    navigationToggleButton_->setIconSize(QSize(20, 20));
    navigationToggleButton_->setFixedSize(48, 32);
    headerLayout->addWidget(navigationToggleButton_);
    headerLayout->addStretch(1);
    paneLayout->addWidget(headerContainer);

    navigationList_ = new QListWidget(navigationPane_);
    navigationList_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    navigationList_->setIconSize(QSize(24, 24));
    paneLayout->addWidget(navigationList_, 1);

    createSidebarBottomAnchors(navigationPane_);

    navigationController_ = std::make_unique<shell::NavigationController>(
        navigationList_, navigationPane_, navigationToggleButton_);
    navigationController_->initialize(
        {tr("Modbus"), tr("Network"), tr("Serial"), tr("Analyzer"), tr("Utilities")});
    navigationController_->setNavigationToolTips(
        {tr("Modbus"), tr("Network"), tr("Serial"), tr("Modbus Frame Analyzer"), tr("Utilities")});

    common::theme_ui::applyNavigationTheme(
        palette(), navigationPane_, navigationToggleButton_, navigationList_,
        themeToggleButton_, settingsButton_, navigationDivider_);
    connect(navigationToggleButton_, &QToolButton::clicked, this, [this]() {
        if (appLifecycleCoordinator_) {
            appLifecycleCoordinator_->onNavigationToggleRequested();
        }
    });
}

void MainWindow::createSidebarBottomAnchors(QWidget* parentPane) {
    auto* paneLayout = qobject_cast<QVBoxLayout*>(parentPane->layout());
    auto* divider = new QFrame(parentPane);
    divider->setFrameShape(QFrame::HLine);
    divider->setFrameShadow(QFrame::Sunken);
    paneLayout->addWidget(divider);

    auto* anchorContainer = new QWidget(parentPane);
    auto* anchorLayout = new QVBoxLayout(anchorContainer);
    anchorLayout->setContentsMargins(4, 6, 4, 6);
    anchorLayout->setSpacing(4);

    auto configureAnchorButton = [](QToolButton* btn) {
        btn->setAutoRaise(true);
        btn->setIconSize(QSize(20, 20));
        btn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        btn->setMinimumHeight(32);
    };

    themeToggleButton_ = new QToolButton(anchorContainer);
    themeToggleButton_->setObjectName(QStringLiteral("sidebarThemeButton"));
    configureAnchorButton(themeToggleButton_);
    anchorLayout->addWidget(themeToggleButton_);

    settingsButton_ = new QToolButton(anchorContainer);
    settingsButton_->setObjectName(QStringLiteral("sidebarSettingsButton"));
    settingsButton_->setCheckable(true);
    settingsButton_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Comma));
    configureAnchorButton(settingsButton_);
    anchorLayout->addWidget(settingsButton_);

    paneLayout->addWidget(anchorContainer);

    connect(themeToggleButton_, &QToolButton::clicked, themeController_, &common::ThemeController::cycleMode);
    connect(settingsButton_, &QToolButton::clicked, this, [this]() {
        if (navigationController_) {
            navigationController_->showSettingsPage();
        }
    });
}

void MainWindow::setupSettingsPage() {
    settingsPage_ = new views::settings::SettingsPage(stackedWidget_);
    settingsPageIndex_ = stackedWidget_->addWidget(settingsPage_);
    connectSettingsPageSignals();
    syncSettingsPageFromController();
}

void MainWindow::connectSettingsPageSignals() {
    connect(settingsPage_, &views::settings::SettingsPage::languageChanged, this, [this](const QString& locale) {
        if (appLifecycleCoordinator_) {
            appLifecycleCoordinator_->onLanguageSelected(locale);
        }
    });
    connect(settingsPage_, &views::settings::SettingsPage::themeModeChanged,
            themeController_, &common::ThemeController::setMode);
    connect(settingsPage_, &views::settings::SettingsPage::modbusSettingsChanged,
            this, [this](int timeoutMs, int retries, int retryIntervalMs, bool retryEnabled) {
                settingsController_->setModbusSettings(timeoutMs, retries, retryIntervalMs, retryEnabled);
                applyModbusSettingsToViews(timeoutMs, retryEnabled ? retries : 0, retryIntervalMs);
            });
    connect(settingsPage_, &views::settings::SettingsPage::modbusAdvancedSettingsChanged,
            this, [this](int unresponsiveThreshold, int pollFrameSampleRate) {
                settingsController_->setUnresponsiveThreshold(unresponsiveThreshold);
                settingsController_->setPollFrameSampleRate(pollFrameSampleRate);
                if (modbusView_) {
                    modbusView_->updateModbusAdvancedSettings(unresponsiveThreshold, pollFrameSampleRate);
                }
            });
    connect(settingsPage_, &views::settings::SettingsPage::addressBaseChanged,
            this, [this](::modbus::address::AddressBase base) {
                settingsController_->setAddressBase(base);
                applyAddressBaseToViews(base);
            });
    connect(settingsPage_, &views::settings::SettingsPage::autoCheckUpdateChanged,
            this, [this](bool enabled) {
                settingsController_->setAutoCheckUpdate(enabled);
            });
    connect(settingsPage_, &views::settings::SettingsPage::updateChannelChanged,
            this, [this](core::update::UpdateChannel channel) {
                settingsController_->setUpdateChannel(channel);
                if (updateCoordinator_) {
                    updateCoordinator_->onUpdateChannelChanged();
                }
            });
    connect(settingsPage_, &views::settings::SettingsPage::checkForUpdatesRequested, this, [this]() {
        if (appLifecycleCoordinator_) {
            appLifecycleCoordinator_->onCheckForUpdatesRequested();
        }
    });
    connect(settingsPage_, &views::settings::SettingsPage::startSilentUpdateRequested, this, [this]() {
        if (updateCoordinator_) updateCoordinator_->startSilentUpdate();
    });
    connect(settingsPage_, &views::settings::SettingsPage::cancelUpdateRequested, this, [this]() {
        if (updateCoordinator_) updateCoordinator_->cancelUpdate();
    });
    connect(settingsPage_, &views::settings::SettingsPage::installPreparedUpdateRequested, this, [this]() {
        if (updateCoordinator_) updateCoordinator_->installPreparedUpdate();
    });
    connect(settingsPage_, &views::settings::SettingsPage::openExternalUrlRequested,
            this, [](const QString& url) {
                const QUrl parsed(url);
                const QString scheme = parsed.scheme().toLower();
                if (parsed.isValid() &&
                    (scheme == QLatin1String("https") || scheme == QLatin1String("http"))) {
                    QDesktopServices::openUrl(parsed);
                }
            });
    connect(settingsPage_, &views::settings::SettingsPage::linuxCommandCopyRequested,
            this, [](const QString& command) {
                if (auto* clipboard = QApplication::clipboard()) clipboard->setText(command);
            });
    connect(settingsPage_, &views::settings::SettingsPage::logLevelChanged, this, [this](int level) {
        logging::SetLogLevel(static_cast<spdlog::level::level_enum>(level));
        settingsController_->setLogLevel(level);
    });
    connect(settingsPage_, &views::settings::SettingsPage::openLogFolderRequested, this, [this]() {
        QDesktopServices::openUrl(QUrl::fromLocalFile(pathResolver_.resolveLogDir()));
    });
    connect(settingsPage_, &views::settings::SettingsPage::openConfigFolderRequested, this, [this]() {
        QDesktopServices::openUrl(QUrl::fromLocalFile(pathResolver_.resolveConfigDir()));
    });
    connect(settingsPage_, &views::settings::SettingsPage::resetWindowLayoutRequested, this, [this]() {
        settingsController_->setMainWindowGeometry(QByteArray());
        settingsController_->setMainWindowState(QByteArray());
        showNormal();
        resize(config::Ui::kMainWindowDefaultWidth, config::Ui::kMainWindowDefaultHeight);
    });
}

void MainWindow::syncSettingsPageFromController() {
    if (!settingsPage_) {
        return;
    }
    int timeoutMs = 0;
    int retries = 0;
    int retryIntervalMs = 0;
    bool retryEnabled = false;
    settingsController_->loadModbusSettings(timeoutMs, retries, retryIntervalMs, retryEnabled);
    settingsPage_->setLanguage(settingsController_->language());
    settingsPage_->setThemeMode(themeController_->currentMode());
    settingsPage_->setModbusSettings(views::settings::ModbusSettingsSnapshot{
        timeoutMs, retries, retryIntervalMs, retryEnabled, settingsController_->addressBase(),
        settingsController_->unresponsiveThreshold(), settingsController_->pollFrameSampleRate()
    });
    settingsPage_->setAutoCheckUpdate(settingsController_->autoCheckUpdate());
    settingsPage_->setUpdateChannel(settingsController_->updateChannel());
    settingsPage_->setLogLevel(static_cast<int>(logging::GetLogLevel()));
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
    syncSettingsPageFromController();
}

void MainWindow::updateThemeUi() {
    common::theme_ui::applyNavigationTheme(
        palette(), navigationPane_, navigationToggleButton_, navigationList_,
        themeToggleButton_, settingsButton_, navigationDivider_);
    if (navigationController_) {
        navigationController_->refreshIcons(palette(), themeController_->currentMode());
    }
    if (settingsPage_) {
        settingsPage_->setThemeMode(themeController_->currentMode());
    }
    updateThemeToggleUi();
}

void MainWindow::updateThemeToggleUi() {
    if (themeToggleButton_) {
        const auto mode = themeController_->currentMode();
        const QString tooltip = (mode == common::Theme::Mode::Auto) ? tr("Theme: Auto") :
                                (mode == common::Theme::Mode::Light) ? tr("Theme: Light") : tr("Theme: Dark");
        themeToggleButton_->setText(tr("Theme"));
        themeToggleButton_->setToolTip(tooltip);
    }
    if (settingsButton_) {
        settingsButton_->setText(tr("Settings"));
        settingsButton_->setToolTip(tr("Settings (Ctrl+,)"));
    }
}

void MainWindow::applyModbusSettingsToViews(int timeoutMs, int retries, int retryIntervalMs) {
    if (modbusView_) {
        modbusView_->updateModbusSettings(timeoutMs, retries, retryIntervalMs);
    }
}

void MainWindow::applyAddressBaseToViews(::modbus::address::AddressBase base) {
    if (modbusView_) {
        modbusView_->updateAddressBase(base);
    }
    if (frameAnalyzer_) {
        frameAnalyzer_->updateAddressBase(base);
    }
    if (utilitiesView_) {
        utilitiesView_->updateAddressBase(base);
    }
    if (settingsPage_) {
        settingsPage_->setAddressBase(base);
    }
}

application::DisclaimerResult MainWindow::showDisclaimerDialog() {
    widgets::DisclaimerDialog dialog(this);
    const bool accepted = (dialog.exec() == QDialog::Accepted);
    return {accepted, accepted ? dialog.chosenLocale() : std::nullopt};
}

void MainWindow::requestQuit() {
    qApp->quit();
}

void MainWindow::setUpdateIndicatorVisible(bool visible) {
    updateIndicatorVisible_ = visible;
    if (navigationController_) {
        navigationController_->setUpdateIndicatorVisible(visible);
    }
    if (settingsPage_) {
        settingsPage_->setUpdateIndicatorVisible(visible);
    }
}

void MainWindow::setUpdateState(const application::UpdateInlineState& state) {
    lastUpdateState_ = state;
    if (settingsPage_) {
        settingsPage_->setUpdateState(state);
    }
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
    updateThemeToggleUi();
    if (settingsPage_) {
        settingsPage_->setLanguage(settingsController_->language());
        settingsPage_->retranslateUi();
    }
    if (updateCoordinator_) {
        updateCoordinator_->refreshIndicators();
    }
}

void MainWindow::changeEvent(QEvent* event) {
    if (event->type() == QEvent::LanguageChange) {
        retranslateUi(effectiveLocale_);
    } else if (event->type() == QEvent::PaletteChange) {
        updateThemeUi();
    }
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
