// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "views/settings/SettingsPage.h"

#include "application/LanguageCoordinator.h"
#include "common/AppIcons.h"
#include "common/ThemeUi.h"

#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QEvent>
#include <QFontDatabase>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTimer>
#include <QVBoxLayout>
#include <spdlog/common.h>

namespace ui::views::settings {

namespace {

constexpr int kSettingsMaxContentWidth = 760;
constexpr int kLinuxCommandHeight = 96;

int normalizeLogLevel(int spdlogLevel) noexcept {
    switch (spdlogLevel) {
    case static_cast<int>(spdlog::level::debug):
    case static_cast<int>(spdlog::level::info):
    case static_cast<int>(spdlog::level::warn):
    case static_cast<int>(spdlog::level::err):
        return spdlogLevel;
    default:
        return static_cast<int>(spdlog::level::info);
    }
}

QString formatLastCheckText(const QString& isoUtc, const QString& neverText) {
    if (isoUtc.trimmed().isEmpty()) {
        return neverText;
    }
    const QDateTime dt = QDateTime::fromString(isoUtc, Qt::ISODate);
    if (!dt.isValid()) {
        return isoUtc;
    }
    return dt.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm"));
}

} // namespace

SettingsPage::SettingsPage(QWidget* parent)
    : QWidget(parent),
      appVersion_(QApplication::applicationVersion()) {
    setupUi();
    retranslateUi();
    applyThemeStyles();
}

void SettingsPage::setupUi() {
    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    scrollArea_ = new QScrollArea(this);
    scrollArea_->setObjectName(QStringLiteral("settingsScrollArea"));
    scrollArea_->setWidgetResizable(true);
    scrollArea_->setFrameShape(QFrame::NoFrame);
    rootLayout->addWidget(scrollArea_);

    auto* scrollHost = new QWidget(scrollArea_);
    auto* centerLayout = new QHBoxLayout(scrollHost);
    centerLayout->setContentsMargins(config::Ui::kPageOuterMarginPx,
                                     config::Ui::kPageOuterMarginPx,
                                     config::Ui::kPageOuterMarginPx,
                                     config::Ui::kPageOuterMarginPx);
    centerLayout->setSpacing(0);

    cardsContainer_ = new QWidget(scrollHost);
    cardsContainer_->setObjectName(QStringLiteral("settingsCardsContainer"));
    cardsContainer_->setMaximumWidth(kSettingsMaxContentWidth);
    cardsContainer_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);

    auto* cardsLayout = new QVBoxLayout(cardsContainer_);
    cardsLayout->setContentsMargins(0, 0, 0, 0);
    cardsLayout->setSpacing(12);

    setupGeneralCard(cardsLayout);
    setupModbusCard(cardsLayout);
    setupUpdatesCard(cardsLayout);
    setupDiagnosticsCard(cardsLayout);
    setupAboutCard(cardsLayout);
    cardsLayout->addStretch(1);

    centerLayout->addWidget(cardsContainer_, 1);
    centerLayout->addStretch(0);
    scrollArea_->setWidget(scrollHost);
}

QFrame* SettingsPage::createCard(const QString& objectName, QLabel*& titleLabel, QVBoxLayout*& bodyLayout) {
    auto* card = new QFrame(cardsContainer_);
    card->setObjectName(objectName);
    card->setFrameShape(QFrame::StyledPanel);

    bodyLayout = new QVBoxLayout(card);
    bodyLayout->setContentsMargins(14, 12, 14, 12);
    bodyLayout->setSpacing(8);

    titleLabel = new QLabel(card);
    QFont titleFont = titleLabel->font();
    titleFont.setBold(true);
    titleLabel->setFont(titleFont);
    bodyLayout->addWidget(titleLabel);
    return card;
}

void SettingsPage::setupGeneralCard(QVBoxLayout* parentLayout) {
    QVBoxLayout* body = nullptr;
    cards_[0] = createCard(QStringLiteral("settingsGeneralCard"), generalTitleLabel_, body);
    auto* form = new QFormLayout();
    form->setContentsMargins(0, 0, 0, 0);
    form->setSpacing(8);

    auto* langRow = new QHBoxLayout();
    langRow->setContentsMargins(0, 0, 0, 0);
    langRow->setSpacing(6);
    languageIconLabel_ = new QLabel(cards_[0]);
    languageIconLabel_->setObjectName(QStringLiteral("settingsLanguageIconLabel"));
    languageIconLabel_->setFixedSize(16, 16);
    languageCombo_ = new QComboBox(cards_[0]);
    languageCombo_->setObjectName(QStringLiteral("settingsLanguageCombo"));
    for (const auto& entry : application::LanguageCoordinator::supportedLanguages()) {
        const QString label = entry.nativeName ? QString::fromUtf8(entry.nativeName) : QString();
        languageCombo_->addItem(label, QString(entry.code));
    }
    langRow->addWidget(languageIconLabel_);
    langRow->addWidget(languageCombo_, 1);
    languageLabel_ = new QLabel(cards_[0]);
    form->addRow(languageLabel_, langRow);

    auto* themeRow = new QHBoxLayout();
    themeRow->setContentsMargins(0, 0, 0, 0);
    themeRow->setSpacing(6);
    themeButtonGroup_ = new QButtonGroup(this);
    themeButtonGroup_->setExclusive(true);
    auto makeThemeBtn = [this, themeRow](const QString& objName, common::Theme::Mode mode) {
        auto* btn = new QPushButton(cards_[0]);
        btn->setObjectName(objName);
        btn->setCheckable(true);
        themeButtonGroup_->addButton(btn, static_cast<int>(mode));
        themeRow->addWidget(btn);
        return btn;
    };
    themeAutoBtn_ = makeThemeBtn(QStringLiteral("settingsThemeAutoBtn"), common::Theme::Mode::Auto);
    themeLightBtn_ = makeThemeBtn(QStringLiteral("settingsThemeLightBtn"), common::Theme::Mode::Light);
    themeDarkBtn_ = makeThemeBtn(QStringLiteral("settingsThemeDarkBtn"), common::Theme::Mode::Dark);
    themeAutoBtn_->setChecked(true);
    themeRow->addStretch(1);
    themeLabel_ = new QLabel(cards_[0]);
    form->addRow(themeLabel_, themeRow);
    body->addLayout(form);
    parentLayout->addWidget(cards_[0]);

    connect(languageCombo_, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (index >= 0) {
            emit languageChanged(languageCombo_->itemData(index).toString());
        }
    });
    connect(themeButtonGroup_, &QButtonGroup::idClicked, this, [this](int id) {
        emit themeModeChanged(static_cast<common::Theme::Mode>(id));
    });
}

void SettingsPage::setupModbusCard(QVBoxLayout* parentLayout) {
    QVBoxLayout* body = nullptr;
    cards_[1] = createCard(QStringLiteral("settingsModbusCard"), modbusTitleLabel_, body);
    auto* form = new QFormLayout();
    form->setContentsMargins(0, 0, 0, 0);
    form->setSpacing(8);

    auto makeSpin = [this](const QString& objName, int minVal, int maxVal, int step, int defVal) {
        auto* spin = new QSpinBox(cards_[1]);
        spin->setObjectName(objName);
        spin->setRange(minVal, maxVal);
        spin->setSingleStep(step);
        spin->setValue(defVal);
        spin->setButtonSymbols(QAbstractSpinBox::NoButtons);
        spin->setAlignment(Qt::AlignCenter);
        return spin;
    };

    timeoutLabel_ = new QLabel(cards_[1]);
    timeoutSpin_ = makeSpin(QStringLiteral("settingsTimeoutSpin"),
                            config::Modbus::kMinTimeoutMs, config::Modbus::kMaxTimeoutMs,
                            config::Modbus::kTimeoutStepMs, config::Modbus::kDefaultTimeoutMs);
    form->addRow(timeoutLabel_, timeoutSpin_);

    retryEnableLabel_ = new QLabel(cards_[1]);
    retryEnableCheck_ = new QCheckBox(cards_[1]);
    retryEnableCheck_->setObjectName(QStringLiteral("settingsRetryEnableCheck"));
    form->addRow(retryEnableLabel_, retryEnableCheck_);

    retryCountLabel_ = new QLabel(cards_[1]);
    retryCountSpin_ = makeSpin(QStringLiteral("settingsRetryCountSpin"),
                               config::Modbus::kMinRetryCount, config::Modbus::kMaxRetryCount,
                               1, config::Modbus::kDefaultRetryCount);
    form->addRow(retryCountLabel_, retryCountSpin_);

    retryIntervalLabel_ = new QLabel(cards_[1]);
    retryIntervalSpin_ = makeSpin(QStringLiteral("settingsRetryIntervalSpin"),
                                  config::Modbus::kMinRetryIntervalMs, config::Modbus::kMaxRetryIntervalMs,
                                  config::Modbus::kRetryIntervalStepMs, config::Modbus::kDefaultRetryIntervalMs);
    form->addRow(retryIntervalLabel_, retryIntervalSpin_);

    addressBaseLabel_ = new QLabel(cards_[1]);
    addressBaseCombo_ = new QComboBox(cards_[1]);
    addressBaseCombo_->setObjectName(QStringLiteral("settingsAddressBaseCombo"));
    addressBaseCombo_->addItem(QString(), static_cast<int>(::modbus::address::AddressBase::Offset0Based));
    addressBaseCombo_->addItem(QString(), static_cast<int>(::modbus::address::AddressBase::PlcAddress1Based));
    form->addRow(addressBaseLabel_, addressBaseCombo_);

    body->addLayout(form);
    parentLayout->addWidget(cards_[1]);
    updateRetryInputsEnabled();

    connect(timeoutSpin_, &QSpinBox::valueChanged, this, [this](int) { emitModbusSettings(); });
    connect(retryCountSpin_, &QSpinBox::valueChanged, this, [this](int) { emitModbusSettings(); });
    connect(retryIntervalSpin_, &QSpinBox::valueChanged, this, [this](int) { emitModbusSettings(); });
    connect(retryEnableCheck_, &QCheckBox::toggled, this, [this](bool) {
        updateRetryInputsEnabled();
        emitModbusSettings();
    });
    connect(addressBaseCombo_, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (index >= 0) {
            emit addressBaseChanged(static_cast<::modbus::address::AddressBase>(
                addressBaseCombo_->itemData(index).toInt()));
        }
    });
}

void SettingsPage::setupUpdatesCard(QVBoxLayout* parentLayout) {
    QVBoxLayout* body = nullptr;
    cards_[2] = createCard(QStringLiteral("settingsUpdatesCard"), updatesTitleLabel_, body);
    auto* form = new QFormLayout();
    form->setContentsMargins(0, 0, 0, 0);
    form->setSpacing(8);

    autoCheckUpdateLabel_ = new QLabel(cards_[2]);
    autoCheckUpdateCheck_ = new QCheckBox(cards_[2]);
    autoCheckUpdateCheck_->setObjectName(QStringLiteral("settingsAutoCheckUpdateCheck"));
    autoCheckUpdateCheck_->setChecked(true);
    form->addRow(autoCheckUpdateLabel_, autoCheckUpdateCheck_);

    updateChannelLabel_ = new QLabel(cards_[2]);
    updateChannelCombo_ = new QComboBox(cards_[2]);
    updateChannelCombo_->setObjectName(QStringLiteral("settingsUpdateChannelCombo"));
    updateChannelCombo_->addItem(QString(), static_cast<int>(core::update::UpdateChannel::Stable));
    updateChannelCombo_->addItem(QString(), static_cast<int>(core::update::UpdateChannel::Prerelease));
    form->addRow(updateChannelLabel_, updateChannelCombo_);
    body->addLayout(form);

    auto* checkRow = new QHBoxLayout();
    lastCheckLabel_ = new QLabel(cards_[2]);
    lastCheckLabel_->setObjectName(QStringLiteral("settingsLastCheckLabel"));
    lastCheckLabel_->setWordWrap(true);
    checkUpdatesBtn_ = new QPushButton(cards_[2]);
    checkUpdatesBtn_->setObjectName(QStringLiteral("settingsCheckUpdatesBtn"));
    checkRow->addWidget(lastCheckLabel_, 1);
    checkRow->addWidget(checkUpdatesBtn_);
    body->addLayout(checkRow);

    setupUpdateInlineArea(body);
    parentLayout->addWidget(cards_[2]);

    connect(autoCheckUpdateCheck_, &QCheckBox::toggled, this, &SettingsPage::autoCheckUpdateChanged);
    connect(updateChannelCombo_, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (index >= 0) {
            emit updateChannelChanged(static_cast<core::update::UpdateChannel>(
                updateChannelCombo_->itemData(index).toInt()));
        }
    });
    connect(checkUpdatesBtn_, &QPushButton::clicked, this, &SettingsPage::checkForUpdatesRequested);
}

void SettingsPage::setupUpdateInlineArea(QVBoxLayout* bodyLayout) {
    updateInlineArea_ = new QWidget(cards_[2]);
    updateInlineArea_->setObjectName(QStringLiteral("settingsUpdateInlineArea"));
    auto* inlineLayout = new QVBoxLayout(updateInlineArea_);
    inlineLayout->setContentsMargins(0, 4, 0, 0);
    inlineLayout->setSpacing(6);

    updateStatusLabel_ = new QLabel(updateInlineArea_);
    updateStatusLabel_->setObjectName(QStringLiteral("settingsUpdateStatusLabel"));
    updateStatusLabel_->setWordWrap(true);
    inlineLayout->addWidget(updateStatusLabel_);

    updateProgressBar_ = new QProgressBar(updateInlineArea_);
    updateProgressBar_->setObjectName(QStringLiteral("settingsUpdateProgressBar"));
    updateProgressBar_->setRange(0, 100);
    inlineLayout->addWidget(updateProgressBar_);

    auto* actionRow = new QHBoxLayout();
    updateNowBtn_ = new QPushButton(updateInlineArea_);
    updateNowBtn_->setObjectName(QStringLiteral("settingsUpdateNowBtn"));
    installRestartBtn_ = new QPushButton(updateInlineArea_);
    installRestartBtn_->setObjectName(QStringLiteral("settingsInstallRestartBtn"));
    cancelUpdateBtn_ = new QPushButton(updateInlineArea_);
    cancelUpdateBtn_->setObjectName(QStringLiteral("settingsCancelUpdateBtn"));
    openDownloadBtn_ = new QPushButton(updateInlineArea_);
    openDownloadBtn_->setObjectName(QStringLiteral("settingsOpenDownloadBtn"));
    actionRow->addWidget(updateNowBtn_);
    actionRow->addWidget(installRestartBtn_);
    actionRow->addWidget(cancelUpdateBtn_);
    actionRow->addWidget(openDownloadBtn_);
    actionRow->addStretch(1);
    inlineLayout->addLayout(actionRow);

    setupLinuxCommandArea(inlineLayout);
    bodyLayout->addWidget(updateInlineArea_);

    connect(updateNowBtn_, &QPushButton::clicked, this, &SettingsPage::startSilentUpdateRequested);
    connect(installRestartBtn_, &QPushButton::clicked, this, &SettingsPage::installPreparedUpdateRequested);
    connect(cancelUpdateBtn_, &QPushButton::clicked, this, &SettingsPage::cancelUpdateRequested);
    connect(openDownloadBtn_, &QPushButton::clicked, this, [this]() {
        emit openDownloadPageRequested(updateState_.downloadUrl);
    });
}

void SettingsPage::setupLinuxCommandArea(QVBoxLayout* bodyLayout) {
    linuxCommandArea_ = new QWidget(updateInlineArea_);
    linuxCommandArea_->setObjectName(QStringLiteral("settingsLinuxCommandArea"));
    auto* layout = new QVBoxLayout(linuxCommandArea_);
    layout->setContentsMargins(0, 4, 0, 0);
    layout->setSpacing(6);

    linuxHintLabel_ = new QLabel(linuxCommandArea_);
    linuxHintLabel_->setWordWrap(true);
    layout->addWidget(linuxHintLabel_);

    linuxCommandEdit_ = new QPlainTextEdit(linuxCommandArea_);
    linuxCommandEdit_->setObjectName(QStringLiteral("settingsLinuxCommandEdit"));
    linuxCommandEdit_->setReadOnly(true);
    linuxCommandEdit_->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    linuxCommandEdit_->setFixedHeight(kLinuxCommandHeight);
    layout->addWidget(linuxCommandEdit_);

    linuxShaLabel_ = new QLabel(linuxCommandArea_);
    linuxShaLabel_->setObjectName(QStringLiteral("settingsLinuxShaLabel"));
    linuxShaLabel_->setWordWrap(true);
    linuxShaLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(linuxShaLabel_);

    auto* copyRow = new QHBoxLayout();
    copyCommandBtn_ = new QPushButton(linuxCommandArea_);
    copyCommandBtn_->setObjectName(QStringLiteral("settingsCopyCommandBtn"));
    copyRow->addWidget(copyCommandBtn_);
    copyRow->addStretch(1);
    layout->addLayout(copyRow);
    bodyLayout->addWidget(linuxCommandArea_);

    connect(copyCommandBtn_, &QPushButton::clicked, this, [this]() {
        emit linuxCommandCopyRequested(updateState_.linuxCommand);
        copyFeedbackActive_ = true;
        copyCommandBtn_->setText(tr("Copied"));
        QTimer::singleShot(1500, this, [this]() {
            copyFeedbackActive_ = false;
            if (copyCommandBtn_) {
                copyCommandBtn_->setText(tr("Copy Commands"));
            }
        });
    });
}

void SettingsPage::setupDiagnosticsCard(QVBoxLayout* parentLayout) {
    QVBoxLayout* body = nullptr;
    cards_[3] = createCard(QStringLiteral("settingsDiagnosticsCard"), diagnosticsTitleLabel_, body);
    auto* form = new QFormLayout();
    form->setContentsMargins(0, 0, 0, 0);
    form->setSpacing(8);

    logLevelLabel_ = new QLabel(cards_[3]);
    logLevelCombo_ = new QComboBox(cards_[3]);
    logLevelCombo_->setObjectName(QStringLiteral("settingsLogLevelCombo"));
    logLevelCombo_->addItem(QString(), static_cast<int>(spdlog::level::debug));
    logLevelCombo_->addItem(QString(), static_cast<int>(spdlog::level::info));
    logLevelCombo_->addItem(QString(), static_cast<int>(spdlog::level::warn));
    logLevelCombo_->addItem(QString(), static_cast<int>(spdlog::level::err));
    logLevelCombo_->setCurrentIndex(1);
    form->addRow(logLevelLabel_, logLevelCombo_);
    body->addLayout(form);

    auto* row = new QHBoxLayout();
    openLogFolderBtn_ = new QPushButton(cards_[3]);
    openLogFolderBtn_->setObjectName(QStringLiteral("settingsOpenLogFolderBtn"));
    row->addWidget(openLogFolderBtn_);
    row->addStretch(1);
    body->addLayout(row);
    parentLayout->addWidget(cards_[3]);

    connect(logLevelCombo_, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (index >= 0) {
            emit logLevelChanged(logLevelCombo_->itemData(index).toInt());
        }
    });
    connect(openLogFolderBtn_, &QPushButton::clicked, this, &SettingsPage::openLogFolderRequested);
}

void SettingsPage::setupAboutCard(QVBoxLayout* parentLayout) {
    QVBoxLayout* body = nullptr;
    cards_[4] = createCard(QStringLiteral("settingsAboutCard"), aboutTitleLabel_, body);

    aboutBodyLabel_ = new QLabel(cards_[4]);
    aboutBodyLabel_->setObjectName(QStringLiteral("settingsAboutBodyLabel"));
    aboutBodyLabel_->setWordWrap(true);
    aboutBodyLabel_->setOpenExternalLinks(true);
    aboutBodyLabel_->setTextInteractionFlags(Qt::TextBrowserInteraction);
    body->addWidget(aboutBodyLabel_);

    auto* row = new QHBoxLayout();
    reviewDisclaimerBtn_ = new QPushButton(cards_[4]);
    reviewDisclaimerBtn_->setObjectName(QStringLiteral("settingsReviewDisclaimerBtn"));
    row->addWidget(reviewDisclaimerBtn_);
    row->addStretch(1);
    body->addLayout(row);
    parentLayout->addWidget(cards_[4]);

    connect(reviewDisclaimerBtn_, &QPushButton::clicked, this, &SettingsPage::reviewDisclaimerRequested);
}

void SettingsPage::setLanguage(const QString& localeCode) {
    if (!languageCombo_) {
        return;
    }
    const QSignalBlocker blocker(languageCombo_);
    const int idx = languageCombo_->findData(localeCode);
    languageCombo_->setCurrentIndex(idx >= 0 ? idx : 0);
}

void SettingsPage::setThemeMode(common::Theme::Mode mode) {
    if (!themeButtonGroup_) {
        return;
    }
    const QSignalBlocker blocker(themeButtonGroup_);
    if (auto* btn = themeButtonGroup_->button(static_cast<int>(mode))) {
        btn->setChecked(true);
    }
}

void SettingsPage::setModbusSettings(const ModbusSettingsSnapshot& settings) {
    {
        const QSignalBlocker b1(timeoutSpin_);
        const QSignalBlocker b2(retryEnableCheck_);
        const QSignalBlocker b3(retryCountSpin_);
        const QSignalBlocker b4(retryIntervalSpin_);
        timeoutSpin_->setValue(settings.timeoutMs);
        retryEnableCheck_->setChecked(settings.retryEnabled);
        retryCountSpin_->setValue(settings.retryCount);
        retryIntervalSpin_->setValue(settings.retryIntervalMs);
    }
    updateRetryInputsEnabled();
    setAddressBase(settings.addressBase);
}

void SettingsPage::setAddressBase(::modbus::address::AddressBase base) {
    if (!addressBaseCombo_) {
        return;
    }
    const QSignalBlocker blocker(addressBaseCombo_);
    const int idx = addressBaseCombo_->findData(static_cast<int>(base));
    if (idx >= 0) {
        addressBaseCombo_->setCurrentIndex(idx);
    }
}

void SettingsPage::setAutoCheckUpdate(bool enabled) {
    if (!autoCheckUpdateCheck_) {
        return;
    }
    const QSignalBlocker blocker(autoCheckUpdateCheck_);
    autoCheckUpdateCheck_->setChecked(enabled);
}

void SettingsPage::setUpdateChannel(core::update::UpdateChannel channel) {
    if (!updateChannelCombo_) {
        return;
    }
    const QSignalBlocker blocker(updateChannelCombo_);
    const int idx = updateChannelCombo_->findData(static_cast<int>(channel));
    updateChannelCombo_->setCurrentIndex(idx >= 0 ? idx : 0);
}

void SettingsPage::setUpdateState(const application::UpdateInlineState& state) {
    updateState_ = state;
    renderUpdateState();
}

void SettingsPage::setLogLevel(int spdlogLevel) {
    if (!logLevelCombo_) {
        return;
    }
    const QSignalBlocker blocker(logLevelCombo_);
    const int normalized = normalizeLogLevel(spdlogLevel);
    const int idx = logLevelCombo_->findData(normalized);
    if (idx >= 0) {
        logLevelCombo_->setCurrentIndex(idx);
    }
}

void SettingsPage::setAppVersion(const QString& version) {
    appVersion_ = version;
    refreshAboutContent();
}

void SettingsPage::emitModbusSettings() {
    emit modbusSettingsChanged(timeoutSpin_->value(),
                               retryCountSpin_->value(),
                               retryIntervalSpin_->value(),
                               retryEnableCheck_->isChecked());
}

void SettingsPage::updateRetryInputsEnabled() {
    const bool enabled = retryEnableCheck_ && retryEnableCheck_->isChecked();
    if (retryCountSpin_) {
        retryCountSpin_->setEnabled(enabled);
    }
    if (retryIntervalSpin_) {
        retryIntervalSpin_->setEnabled(enabled);
    }
}

void SettingsPage::renderUpdateState() {
    using Phase = application::UpdateInlinePhase;

    if (checkUpdatesBtn_) {
        checkUpdatesBtn_->setEnabled(updateState_.canCheckNow);
    }
    if (updateChannelCombo_) {
        updateChannelCombo_->setEnabled(updateState_.canCheckNow);
    }
    if (lastCheckLabel_) {
        lastCheckLabel_->setText(tr("Last checked: %1").arg(
            formatLastCheckText(updateState_.lastCheckUtc, tr("Never"))));
    }

    const bool showInline = (updateState_.phase != Phase::Idle);
    updateInlineArea_->setVisible(showInline);
    if (!showInline) {
        return;
    }

    QString summary;
    QColor statusColor = palette().color(QPalette::WindowText);
    switch (updateState_.phase) {
    case Phase::Idle:
        break;
    case Phase::Checking:
        summary = tr("Checking for updates...");
        statusColor = common::theme_ui::infoTextColor(palette());
        break;
    case Phase::UpToDate:
        summary = updateState_.statusMessage.isEmpty()
            ? tr("You are using the latest version: v%1").arg(updateState_.currentVersion)
            : updateState_.statusMessage;
        statusColor = common::theme_ui::successTextColor(palette());
        break;
    case Phase::Available:
        summary = tr("Update available: v%1 -> v%2").arg(updateState_.currentVersion, updateState_.latestVersion);
        statusColor = common::theme_ui::infoTextColor(palette());
        break;
    case Phase::Downloading:
        summary = tr("Downloading update v%1...").arg(updateState_.latestVersion);
        statusColor = common::theme_ui::infoTextColor(palette());
        break;
    case Phase::Verifying:
        summary = tr("Verifying downloaded package...");
        statusColor = common::theme_ui::infoTextColor(palette());
        break;
    case Phase::ReadyToInstall:
        summary = tr("Update v%1 verified and ready to install.").arg(updateState_.latestVersion);
        statusColor = common::theme_ui::successTextColor(palette());
        break;
    case Phase::Error:
        summary = updateState_.statusMessage.isEmpty() ? tr("Update failed.") : updateState_.statusMessage;
        statusColor = common::theme_ui::errorTextColor(palette());
        break;
    }

    updateStatusLabel_->setText(summary);
    updateStatusLabel_->setStyleSheet(common::theme_ui::colorTextStyleSheet(statusColor, true));
    renderUpdateActions();
}

void SettingsPage::renderUpdateActions() {
    using Phase = application::UpdateInlinePhase;
    const bool isDownloading = (updateState_.phase == Phase::Downloading);
    const bool isVerifying = (updateState_.phase == Phase::Verifying);
    const bool isAvailable = (updateState_.phase == Phase::Available);
    const bool isReady = (updateState_.phase == Phase::ReadyToInstall);
    const bool isAutoInstaller =
        (updateState_.installMode == core::update::UpdateInstallMode::AutomaticInstaller) &&
        (updateState_.guidance == core::update::UpdateGuidance::AutomaticInstaller);
    const bool isLinuxCommand =
        isAvailable &&
        (updateState_.guidance == core::update::UpdateGuidance::TerminalCommand) &&
        !updateState_.linuxCommand.isEmpty();

    updateProgressBar_->setVisible(isDownloading || isVerifying);
    if (isVerifying || (isDownloading && updateState_.progressPercent < 0)) {
        updateProgressBar_->setRange(0, 0);
    } else if (isDownloading) {
        updateProgressBar_->setRange(0, 100);
        updateProgressBar_->setValue(qBound(0, updateState_.progressPercent, 100));
    }

    updateNowBtn_->setVisible(isAvailable && isAutoInstaller);
    installRestartBtn_->setVisible(isReady);
    cancelUpdateBtn_->setVisible(isDownloading || isVerifying);
    openDownloadBtn_->setVisible(isAvailable && !updateState_.downloadUrl.isEmpty());
    openDownloadBtn_->setText(isAutoInstaller ? tr("Download Full Package") : tr("Open Download Page"));

    linuxCommandArea_->setVisible(isLinuxCommand);
    if (isLinuxCommand) {
        linuxCommandEdit_->setPlainText(updateState_.linuxCommand);
        linuxShaLabel_->setText(updateState_.linuxSha256.isEmpty()
            ? tr("SHA-256: unavailable for this release")
            : tr("SHA-256: %1").arg(updateState_.linuxSha256));
    }
}

void SettingsPage::retranslateUi() {
    retranslateGeneralAndModbus();
    retranslateUpdatesAndDiagnostics();
    aboutTitleLabel_->setText(tr("About"));
    reviewDisclaimerBtn_->setText(tr("Review Disclaimer"));
    refreshAboutContent();
    renderUpdateState();
}

void SettingsPage::retranslateGeneralAndModbus() {
    generalTitleLabel_->setText(tr("General"));
    languageLabel_->setText(tr("Language:"));
    {
        const QSignalBlocker blocker(languageCombo_);
        const int sysIdx = languageCombo_->findData(QString::fromLatin1(config::App::kLocaleSystem));
        if (sysIdx >= 0) {
            languageCombo_->setItemText(sysIdx, tr("Follow System"));
        }
    }
    themeLabel_->setText(tr("Theme:"));
    themeAutoBtn_->setText(tr("Auto"));
    themeLightBtn_->setText(tr("Light"));
    themeDarkBtn_->setText(tr("Dark"));

    modbusTitleLabel_->setText(tr("Modbus"));
    timeoutLabel_->setText(tr("Request Timeout (ms):"));
    retryEnableLabel_->setText(tr("Enable Retry:"));
    retryCountLabel_->setText(tr("Retry Count:"));
    retryIntervalLabel_->setText(tr("Retry Interval (ms):"));
    addressBaseLabel_->setText(tr("Address Mode:"));
    {
        const QSignalBlocker blocker(addressBaseCombo_);
        addressBaseCombo_->setItemText(0, tr("Offset (0-based)"));
        addressBaseCombo_->setItemText(1, tr("PLC Address (1-based)"));
    }
}

void SettingsPage::retranslateUpdatesAndDiagnostics() {
    updatesTitleLabel_->setText(tr("Updates"));
    autoCheckUpdateLabel_->setText(tr("Auto-Check on Startup:"));
    updateChannelLabel_->setText(tr("Update Channel:"));
    {
        const QSignalBlocker blocker(updateChannelCombo_);
        updateChannelCombo_->setItemText(0, tr("Stable"));
        updateChannelCombo_->setItemText(1, tr("Pre-release"));
    }
    checkUpdatesBtn_->setText(tr("Check for Updates"));
    updateNowBtn_->setText(tr("Update Main Program"));
    installRestartBtn_->setText(tr("Install & Restart Now"));
    cancelUpdateBtn_->setText(tr("Cancel"));
    linuxHintLabel_->setText(tr("Quit Modbus-Tools before running step 3. Paste each block into a terminal, in order."));
    copyCommandBtn_->setText(copyFeedbackActive_ ? tr("Copied") : tr("Copy Commands"));

    diagnosticsTitleLabel_->setText(tr("Diagnostics"));
    logLevelLabel_->setText(tr("Log Level:"));
    {
        const QSignalBlocker blocker(logLevelCombo_);
        logLevelCombo_->setItemText(0, tr("Debug"));
        logLevelCombo_->setItemText(1, tr("Info"));
        logLevelCombo_->setItemText(2, tr("Warning"));
        logLevelCombo_->setItemText(3, tr("Error"));
    }
    openLogFolderBtn_->setText(tr("Open Log Folder"));
}

void SettingsPage::refreshAboutContent() {
    if (!aboutBodyLabel_) {
        return;
    }
    const QString versionDisplay = appVersion_.isEmpty() ? QStringLiteral("0.0.0") : appVersion_;
    const QString html = QStringLiteral(
        "<p><b>Modbus-Tools</b> &nbsp; v%1</p>"
        "<p>%2</p>"
        "<p>%3<br/>%4<br/>%5</p>"
        "<p><a href=\"https://github.com/mingyucheng692/Modbus-Tools\">%6</a> &nbsp;|&nbsp; "
        "<a href=\"https://github.com/mingyucheng692/Modbus-Tools/issues\">%7</a></p>"
        "<p><small>%8</small></p>")
        .arg(versionDisplay.toHtmlEscaped(),
             tr("An open-source Modbus communication debugging assistant."),
             tr("Developer: mingyucheng692"),
             tr("License: MIT License"),
             tr("Icons by Lucide (ISC License)"),
             tr("GitHub Repository"),
             tr("Issue Tracker"),
             tr("This software is provided \"as is\" without warranty of any kind."));
    aboutBodyLabel_->setText(html);
}

void SettingsPage::applyThemeStyles() {
    const QPalette pal = palette();
    for (QFrame* card : cards_) {
        if (card) {
            card->setStyleSheet(common::theme_ui::sectionCardStyleSheet(pal, card->objectName()));
        }
    }
    const QString toggleCss = common::theme_ui::checkableToggleStyleSheet(pal, common::theme_ui::ToggleTone::Info);
    themeAutoBtn_->setStyleSheet(toggleCss);
    themeLightBtn_->setStyleSheet(toggleCss);
    themeDarkBtn_->setStyleSheet(toggleCss);

    const QString primaryCss = common::theme_ui::primaryActionStyleSheet(pal);
    const QString neutralCss = common::theme_ui::neutralActionStyleSheet(pal);
    updateNowBtn_->setStyleSheet(primaryCss);
    installRestartBtn_->setStyleSheet(primaryCss);
    checkUpdatesBtn_->setStyleSheet(neutralCss);
    cancelUpdateBtn_->setStyleSheet(neutralCss);
    openDownloadBtn_->setStyleSheet(neutralCss);
    copyCommandBtn_->setStyleSheet(neutralCss);
    openLogFolderBtn_->setStyleSheet(neutralCss);
    reviewDisclaimerBtn_->setStyleSheet(neutralCss);

    updateLanguageIcon();
    renderUpdateState();
}

void SettingsPage::updateLanguageIcon() {
    if (!languageIconLabel_) {
        return;
    }
    const QIcon icon = common::loadIcon(common::AppIcon::Language,
                                        common::theme_ui::mutedTextColor(palette()),
                                        16);
    languageIconLabel_->setPixmap(icon.pixmap(16, 16));
}

void SettingsPage::changeEvent(QEvent* event) {
    if (event->type() == QEvent::PaletteChange) {
        applyThemeStyles();
    }
    QWidget::changeEvent(event);
}

} // namespace ui::views::settings
