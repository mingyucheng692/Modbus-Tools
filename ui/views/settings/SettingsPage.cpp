// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "views/settings/SettingsPage.h"

#include "application/LanguageCoordinator.h"
#include "common/AppIcons.h"
#include "common/ThemeUi.h"
#include "views/settings/AboutUpdateView.h"
#include "views/settings/SettingsSectionWidgets.h"
#include "widgets/CompactStackedWidget.h"
#include "widgets/DisclaimerDialog.h"

#include <QApplication>
#include <QComboBox>
#include <QEvent>
#include <QFont>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>
#include <spdlog/common.h>

namespace ui::views::settings {

namespace {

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

QSpinBox* makeModbusSpin(QWidget* parent, const QString& objName, int minVal, int maxVal, int step, int defVal) {
    auto* spin = new QSpinBox(parent);
    spin->setObjectName(objName);
    spin->setRange(minVal, maxVal);
    spin->setSingleStep(step);
    spin->setValue(defVal);
    spin->setButtonSymbols(QAbstractSpinBox::NoButtons);
    spin->setAlignment(Qt::AlignCenter);
    spin->setMinimumWidth(88);
    return spin;
}

QWidget* wrapSubpageLayout(QWidget* parent, QVBoxLayout*& layoutOut) {
    auto* page = new QWidget(parent);
    layoutOut = new QVBoxLayout(page);
    layoutOut->setContentsMargins(0, 0, 0, 0);
    layoutOut->setSpacing(10);
    return page;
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
    scrollArea_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    rootLayout->addWidget(scrollArea_);

    auto* scrollHost = new QWidget(scrollArea_);
    auto* hostLayout = new QHBoxLayout(scrollHost);
    hostLayout->setContentsMargins(config::Ui::kPageOuterMarginPx,
                                   config::Ui::kPageOuterMarginPx,
                                   config::Ui::kPageOuterMarginPx,
                                   config::Ui::kPageOuterMarginPx);
    hostLayout->setSpacing(0);

    cardsContainer_ = new QWidget(scrollHost);
    cardsContainer_->setObjectName(QStringLiteral("settingsCardsContainer"));
    cardsContainer_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);

    auto* containerLayout = new QVBoxLayout(cardsContainer_);
    containerLayout->setContentsMargins(0, 0, 0, 0);
    containerLayout->setSpacing(10);

    setupHeader(containerLayout);

    subpageStack_ = new widgets::CompactStackedWidget(cardsContainer_);
    subpageStack_->setObjectName(QStringLiteral("settingsSubpageStack"));
    containerLayout->addWidget(subpageStack_, 1);

    setupHomePage();
    setupLanguageSubpage();
    setupThemeSubpage();
    setupModbusSubpage();
    setupDiagnosticsSubpage();
    setupDisclaimerSubpage();
    setupAboutUpdateSubpage();

    hostLayout->addWidget(cardsContainer_, 1);
    scrollArea_->setWidget(scrollHost);
    navigateToSubpage(Subpage::Home);
}

void SettingsPage::setupHeader(QVBoxLayout* containerLayout) {
    auto* headerRow = new QHBoxLayout();
    headerRow->setContentsMargins(0, 2, 0, 2);
    headerRow->setSpacing(8);

    backButton_ = new QToolButton(cardsContainer_);
    backButton_->setObjectName(QStringLiteral("settingsBackButton"));
    backButton_->setAutoRaise(true);
    backButton_->setIconSize(QSize(18, 18));
    backButton_->setFixedSize(30, 30);
    backButton_->setCursor(Qt::PointingHandCursor);
    headerRow->addWidget(backButton_);

    pageTitleLabel_ = new QLabel(cardsContainer_);
    pageTitleLabel_->setObjectName(QStringLiteral("settingsPageTitleLabel"));
    QFont titleFont = pageTitleLabel_->font();
    titleFont.setPointSizeF(qMax(12.0, titleFont.pointSizeF() + 2.0));
    titleFont.setBold(true);
    pageTitleLabel_->setFont(titleFont);
    headerRow->addWidget(pageTitleLabel_, 1);

    containerLayout->addLayout(headerRow);
    connect(backButton_, &QToolButton::clicked, this, [this]() {
        navigateToSubpage(Subpage::Home);
    });
}

void SettingsPage::setupHomePage() {
    QVBoxLayout* layout = nullptr;
    QWidget* homePage = wrapSubpageLayout(subpageStack_, layout);
    homePage->setObjectName(QStringLiteral("settingsHomePage"));

    generalHeaderLabel_ = createSettingsSectionHeader(QString(), homePage);
    layout->addWidget(generalHeaderLabel_);

    auto* generalCard = new SettingsGroupCard(homePage);
    generalCard->setObjectName(QStringLiteral("settingsGeneralGroupCard"));

    auto addNavRow = [generalCard](const QString& objName, common::AppIcon icon) {
        auto* row = new SettingsItemRow(generalCard);
        row->setObjectName(objName);
        row->setIcon(icon);
        row->setTrailingIcon(common::AppIcon::ChevronRight);
        row->setClickable(true);
        generalCard->addRowWidget(row);
        return row;
    };

    languageRow_ = addNavRow(QStringLiteral("settingsLanguageRow"), common::AppIcon::Language);
    themeRow_ = addNavRow(QStringLiteral("settingsThemeRow"), common::AppIcon::Palette);
    modbusRow_ = addNavRow(QStringLiteral("settingsModbusRow"), common::AppIcon::Sliders);
    diagnosticsRow_ = addNavRow(QStringLiteral("settingsDiagnosticsRow"), common::AppIcon::FileText);
    layout->addWidget(generalCard);

    otherHeaderLabel_ = createSettingsSectionHeader(QString(), homePage);
    layout->addWidget(otherHeaderLabel_);

    auto* otherCard = new SettingsGroupCard(homePage);
    otherCard->setObjectName(QStringLiteral("settingsOtherGroupCard"));

    disclaimerRow_ = new SettingsItemRow(otherCard);
    disclaimerRow_->setObjectName(QStringLiteral("settingsDisclaimerRow"));
    disclaimerRow_->setIcon(common::AppIcon::Scale);
    disclaimerRow_->setTrailingIcon(common::AppIcon::ChevronRight);
    disclaimerRow_->setClickable(true);
    otherCard->addRowWidget(disclaimerRow_);

    aboutRow_ = new SettingsItemRow(otherCard);
    aboutRow_->setObjectName(QStringLiteral("settingsAboutRow"));
    aboutRow_->setIcon(common::AppIcon::Info);
    aboutRow_->setTrailingIcon(common::AppIcon::ChevronRight);
    aboutRow_->setClickable(true);
    otherCard->addRowWidget(aboutRow_);
    layout->addWidget(otherCard);
    layout->addStretch(1);

    subpageStack_->addWidget(homePage);

    connect(languageRow_, &SettingsItemRow::clicked, this, [this]() { navigateToSubpage(Subpage::Language); });
    connect(themeRow_, &SettingsItemRow::clicked, this, [this]() { navigateToSubpage(Subpage::Theme); });
    connect(modbusRow_, &SettingsItemRow::clicked, this, [this]() { navigateToSubpage(Subpage::Modbus); });
    connect(diagnosticsRow_, &SettingsItemRow::clicked, this, [this]() { navigateToSubpage(Subpage::Diagnostics); });
    connect(disclaimerRow_, &SettingsItemRow::clicked, this, [this]() { navigateToSubpage(Subpage::Disclaimer); });
    connect(aboutRow_, &SettingsItemRow::clicked, this, [this]() { navigateToSubpage(Subpage::AboutUpdate); });
}

SettingsGroupCard* SettingsPage::buildRadioGroupCard(QWidget* parent,
                                                       const std::vector<std::pair<QString, QVariant>>& specs,
                                                       std::vector<RadioOption>& outOptions,
                                                       const std::function<void(const QVariant&)>& onSelected) {
    auto* card = new SettingsGroupCard(parent);
    outOptions.clear();
    outOptions.reserve(specs.size());

    for (const auto& [objName, value] : specs) {
        auto* row = new SettingsItemRow(card);
        row->setObjectName(objName);
        row->setClickable(true);
        card->addRowWidget(row);
        outOptions.push_back(RadioOption{row, value, QString()});
        connect(row, &SettingsItemRow::clicked, this, [value, onSelected]() {
            if (onSelected) {
                onSelected(value);
            }
        });
    }
    return card;
}

void SettingsPage::applyRadioSelection(std::vector<RadioOption>& options,
                                         const QVariant& activeValue,
                                         SettingsItemRow* summaryRow) {
    QString activeLabel;
    for (const auto& option : options) {
        const bool selected = (option.value == activeValue);
        option.row->setTrailingIcon(selected ? std::optional<common::AppIcon>(common::AppIcon::Check)
                                             : std::nullopt);
        if (selected) {
            activeLabel = option.label;
        }
    }
    if (summaryRow) {
        summaryRow->setSummaryText(activeLabel);
    }
}

void SettingsPage::setupLanguageSubpage() {
    QVBoxLayout* layout = nullptr;
    QWidget* page = wrapSubpageLayout(subpageStack_, layout);
    page->setObjectName(QStringLiteral("settingsLanguageSubpage"));

    std::vector<std::pair<QString, QVariant>> specs;
    for (const auto& entry : application::LanguageCoordinator::supportedLanguages()) {
        const QString code = QString::fromLatin1(entry.code);
        specs.emplace_back(QStringLiteral("settingsLangOption_%1").arg(code), QVariant(code));
    }

    auto* card = buildRadioGroupCard(page, specs, languageOptions_, [this](const QVariant& val) {
        const QString locale = val.toString();
        setLanguage(locale);
        emit languageChanged(locale);
    });
    layout->addWidget(card);
    layout->addStretch(1);
    subpageStack_->addWidget(page);
}

void SettingsPage::setupThemeSubpage() {
    QVBoxLayout* layout = nullptr;
    QWidget* page = wrapSubpageLayout(subpageStack_, layout);
    page->setObjectName(QStringLiteral("settingsThemeSubpage"));

    const std::vector<std::pair<QString, QVariant>> specs = {
        {QStringLiteral("settingsThemeOption_Auto"), static_cast<int>(common::Theme::Mode::Auto)},
        {QStringLiteral("settingsThemeOption_Light"), static_cast<int>(common::Theme::Mode::Light)},
        {QStringLiteral("settingsThemeOption_Dark"), static_cast<int>(common::Theme::Mode::Dark)},
    };

    auto* card = buildRadioGroupCard(page, specs, themeOptions_, [this](const QVariant& val) {
        const auto mode = static_cast<common::Theme::Mode>(val.toInt());
        setThemeMode(mode);
        emit themeModeChanged(mode);
    });
    layout->addWidget(card);
    layout->addStretch(1);
    subpageStack_->addWidget(page);
}

void SettingsPage::setupModbusSubpage() {
    QVBoxLayout* layout = nullptr;
    QWidget* page = wrapSubpageLayout(subpageStack_, layout);
    page->setObjectName(QStringLiteral("settingsModbusSubpage"));

    auto* card = new SettingsGroupCard(page);
    card->setObjectName(QStringLiteral("settingsModbusGroupCard"));

    auto addControlRow = [card](const QString& rowName, QWidget* control) {
        auto* row = new SettingsItemRow(card);
        row->setObjectName(rowName);
        row->setRightWidget(control);
        card->addRowWidget(row);
        return row;
    };

    timeoutSpin_ = makeModbusSpin(card, QStringLiteral("settingsTimeoutSpin"),
                                  config::Modbus::kMinTimeoutMs, config::Modbus::kMaxTimeoutMs,
                                  config::Modbus::kTimeoutStepMs, config::Modbus::kDefaultTimeoutMs);
    timeoutRow_ = addControlRow(QStringLiteral("settingsTimeoutRow"), timeoutSpin_);

    retryEnableSwitch_ = new SettingsSwitch(card);
    retryEnableSwitch_->setObjectName(QStringLiteral("settingsRetryEnableSwitch"));
    retryEnableRow_ = addControlRow(QStringLiteral("settingsRetryEnableRow"), retryEnableSwitch_);

    retryCountSpin_ = makeModbusSpin(card, QStringLiteral("settingsRetryCountSpin"),
                                     config::Modbus::kMinRetryCount, config::Modbus::kMaxRetryCount,
                                     1, config::Modbus::kDefaultRetryCount);
    retryCountRow_ = addControlRow(QStringLiteral("settingsRetryCountRow"), retryCountSpin_);

    retryIntervalSpin_ = makeModbusSpin(card, QStringLiteral("settingsRetryIntervalSpin"),
                                        config::Modbus::kMinRetryIntervalMs, config::Modbus::kMaxRetryIntervalMs,
                                        config::Modbus::kRetryIntervalStepMs, config::Modbus::kDefaultRetryIntervalMs);
    retryIntervalRow_ = addControlRow(QStringLiteral("settingsRetryIntervalRow"), retryIntervalSpin_);

    addressBaseCombo_ = new QComboBox(card);
    addressBaseCombo_->setObjectName(QStringLiteral("settingsAddressBaseCombo"));
    addressBaseCombo_->addItem(QString(), static_cast<int>(::modbus::address::AddressBase::Offset0Based));
    addressBaseCombo_->addItem(QString(), static_cast<int>(::modbus::address::AddressBase::PlcAddress1Based));
    addressBaseRow_ = addControlRow(QStringLiteral("settingsAddressBaseRow"), addressBaseCombo_);

    layout->addWidget(card);

    modbusAdvancedHeaderLabel_ = createSettingsSectionHeader(QString(), page);
    layout->addWidget(modbusAdvancedHeaderLabel_);
    auto* advCard = new SettingsGroupCard(page);
    advCard->setObjectName(QStringLiteral("settingsModbusAdvancedGroupCard"));
    auto addAdvRow = [advCard](const QString& rowName, QWidget* control) {
        auto* row = new SettingsItemRow(advCard);
        row->setObjectName(rowName);
        row->setRightWidget(control);
        advCard->addRowWidget(row);
        return row;
    };
    unresponsiveThresholdSpin_ = makeModbusSpin(
        advCard, QStringLiteral("settingsUnresponsiveThresholdSpin"),
        config::Modbus::kMinUnresponsiveThreshold, config::Modbus::kMaxUnresponsiveThreshold,
        1, config::Modbus::kDefaultUnresponsiveThreshold);
    unresponsiveThresholdRow_ = addAdvRow(QStringLiteral("settingsUnresponsiveThresholdRow"), unresponsiveThresholdSpin_);

    pollFrameSampleRateSpin_ = makeModbusSpin(
        advCard, QStringLiteral("settingsPollFrameSampleRateSpin"),
        config::Ui::kMinPollFrameSampleRate, config::Ui::kMaxPollFrameSampleRate,
        1, config::Ui::kPollFrameSampleRate);
    pollFrameSampleRateRow_ = addAdvRow(QStringLiteral("settingsPollFrameSampleRateRow"), pollFrameSampleRateSpin_);

    layout->addWidget(advCard);
    layout->addStretch(1);
    subpageStack_->addWidget(page);
    updateRetryInputsEnabled();

    auto emitAdvanced = [this](int) {
        emit modbusAdvancedSettingsChanged(unresponsiveThresholdSpin_->value(),
                                           pollFrameSampleRateSpin_->value());
    };
    connect(unresponsiveThresholdSpin_, &QSpinBox::valueChanged, this, emitAdvanced);
    connect(pollFrameSampleRateSpin_, &QSpinBox::valueChanged, this, emitAdvanced);

    connect(timeoutSpin_, &QSpinBox::valueChanged, this, [this](int) {
        updateModbusSummary();
        emitModbusSettings();
    });
    connect(retryCountSpin_, &QSpinBox::valueChanged, this, [this](int) {
        updateModbusSummary();
        emitModbusSettings();
    });
    connect(retryIntervalSpin_, &QSpinBox::valueChanged, this, [this](int) { emitModbusSettings(); });
    connect(retryEnableSwitch_, &SettingsSwitch::toggled, this, [this](bool) {
        updateRetryInputsEnabled();
        updateModbusSummary();
        emitModbusSettings();
    });
    connect(addressBaseCombo_, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (index >= 0) {
            updateModbusSummary();
            emit addressBaseChanged(static_cast<::modbus::address::AddressBase>(
                addressBaseCombo_->itemData(index).toInt()));
        }
    });
}

void SettingsPage::setupDiagnosticsSubpage() {
    QVBoxLayout* layout = nullptr;
    QWidget* page = wrapSubpageLayout(subpageStack_, layout);
    page->setObjectName(QStringLiteral("settingsDiagnosticsSubpage"));

    logLevelHeaderLabel_ = createSettingsSectionHeader(QString(), page);
    layout->addWidget(logLevelHeaderLabel_);

    const std::vector<std::pair<QString, QVariant>> specs = {
        {QStringLiteral("settingsLogLevelOption_debug"), static_cast<int>(spdlog::level::debug)},
        {QStringLiteral("settingsLogLevelOption_info"), static_cast<int>(spdlog::level::info)},
        {QStringLiteral("settingsLogLevelOption_warn"), static_cast<int>(spdlog::level::warn)},
        {QStringLiteral("settingsLogLevelOption_err"), static_cast<int>(spdlog::level::err)},
    };

    auto* levelCard = buildRadioGroupCard(page, specs, logLevelOptions_, [this](const QVariant& val) {
        const int level = val.toInt();
        setLogLevel(level);
        emit logLevelChanged(level);
    });
    layout->addWidget(levelCard);

    auto* actionCard = new SettingsGroupCard(page);
    auto addActionRow = [actionCard](const QString& objName, common::AppIcon icon, bool external) {
        auto* row = new SettingsItemRow(actionCard);
        row->setObjectName(objName);
        row->setIcon(icon);
        if (external) {
            row->setTrailingIcon(common::AppIcon::ExternalLink);
        }
        row->setClickable(true);
        actionCard->addRowWidget(row);
        return row;
    };
    openLogFolderRow_ = addActionRow(QStringLiteral("settingsOpenLogFolderRow"), common::AppIcon::FileText, true);
    openConfigFolderRow_ = addActionRow(QStringLiteral("settingsOpenConfigFolderRow"), common::AppIcon::Sliders, true);
    resetWindowLayoutRow_ = addActionRow(QStringLiteral("settingsResetWindowLayoutRow"), common::AppIcon::RefreshCw, false);
    layout->addWidget(actionCard);
    layout->addStretch(1);

    subpageStack_->addWidget(page);
    connect(openLogFolderRow_, &SettingsItemRow::clicked, this, &SettingsPage::openLogFolderRequested);
    connect(openConfigFolderRow_, &SettingsItemRow::clicked, this, &SettingsPage::openConfigFolderRequested);
    connect(resetWindowLayoutRow_, &SettingsItemRow::clicked, this, &SettingsPage::resetWindowLayoutRequested);
}

void SettingsPage::setupDisclaimerSubpage() {
    QVBoxLayout* layout = nullptr;
    QWidget* page = wrapSubpageLayout(subpageStack_, layout);
    page->setObjectName(QStringLiteral("settingsDisclaimerSubpage"));

    auto* card = new SettingsGroupCard(page);
    card->setObjectName(QStringLiteral("settingsDisclaimerGroupCard"));

    auto* bodyContainer = new QWidget(card);
    auto* bodyLayout = new QVBoxLayout(bodyContainer);
    bodyLayout->setContentsMargins(14, 12, 14, 12);
    disclaimerBodyLabel_ = new QLabel(bodyContainer);
    disclaimerBodyLabel_->setObjectName(QStringLiteral("settingsDisclaimerBodyLabel"));
    disclaimerBodyLabel_->setWordWrap(true);
    disclaimerBodyLabel_->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    bodyLayout->addWidget(disclaimerBodyLabel_);
    card->addRowWidget(bodyContainer);

    disclaimerLearnMoreRow_ = new SettingsItemRow(card);
    disclaimerLearnMoreRow_->setObjectName(QStringLiteral("settingsDisclaimerLearnMoreRow"));
    disclaimerLearnMoreRow_->setIcon(common::AppIcon::Code);
    disclaimerLearnMoreRow_->setTrailingIcon(common::AppIcon::ExternalLink);
    disclaimerLearnMoreRow_->setClickable(true);
    card->addRowWidget(disclaimerLearnMoreRow_);

    layout->addWidget(card);
    layout->addStretch(1);
    subpageStack_->addWidget(page);

    connect(disclaimerLearnMoreRow_, &SettingsItemRow::clicked, this, [this]() {
        emit openExternalUrlRequested(widgets::DisclaimerDialog::repositoryUrl());
    });
}

void SettingsPage::setupAboutUpdateSubpage() {
    aboutUpdateView_ = new AboutUpdateView(subpageStack_);
    aboutUpdateView_->setObjectName(QStringLiteral("settingsAboutUpdateView"));
    subpageStack_->addWidget(aboutUpdateView_);

    connect(aboutUpdateView_, &AboutUpdateView::autoCheckUpdateChanged, this, &SettingsPage::autoCheckUpdateChanged);
    connect(aboutUpdateView_, &AboutUpdateView::updateChannelChanged, this, &SettingsPage::updateChannelChanged);
    connect(aboutUpdateView_, &AboutUpdateView::checkForUpdatesRequested, this, &SettingsPage::checkForUpdatesRequested);
    connect(aboutUpdateView_, &AboutUpdateView::startSilentUpdateRequested, this, &SettingsPage::startSilentUpdateRequested);
    connect(aboutUpdateView_, &AboutUpdateView::cancelUpdateRequested, this, &SettingsPage::cancelUpdateRequested);
    connect(aboutUpdateView_, &AboutUpdateView::installPreparedUpdateRequested,
            this, &SettingsPage::installPreparedUpdateRequested);
    connect(aboutUpdateView_, &AboutUpdateView::openExternalUrlRequested, this, &SettingsPage::openExternalUrlRequested);
    connect(aboutUpdateView_, &AboutUpdateView::linuxCommandCopyRequested, this, &SettingsPage::linuxCommandCopyRequested);
}

void SettingsPage::navigateToSubpage(Subpage page) {
    if (!subpageStack_) {
        return;
    }
    subpageStack_->setCurrentIndex(static_cast<int>(page));
    if (scrollArea_ && scrollArea_->verticalScrollBar()) {
        scrollArea_->verticalScrollBar()->setValue(0);
    }
    updateHeader();
}

void SettingsPage::updateHeader() {
    if (!subpageStack_ || !backButton_ || !pageTitleLabel_) {
        return;
    }
    const auto current = static_cast<Subpage>(subpageStack_->currentIndex());
    backButton_->setVisible(current != Subpage::Home);

    switch (current) {
    case Subpage::Home:
        pageTitleLabel_->setText(tr("Settings"));
        break;
    case Subpage::Language:
        pageTitleLabel_->setText(tr("Language"));
        break;
    case Subpage::Theme:
        pageTitleLabel_->setText(tr("Theme"));
        break;
    case Subpage::Modbus:
        pageTitleLabel_->setText(tr("Modbus Defaults"));
        break;
    case Subpage::Diagnostics:
        pageTitleLabel_->setText(tr("Diagnostics & Logs"));
        break;
    case Subpage::Disclaimer:
        pageTitleLabel_->setText(widgets::DisclaimerDialog::disclaimerTitleText());
        break;
    case Subpage::AboutUpdate:
        pageTitleLabel_->setText(tr("About & Updates"));
        break;
    }
}

void SettingsPage::setLanguage(const QString& localeCode) {
    currentLocale_ = localeCode.isEmpty() ? QString::fromLatin1(config::App::kLocaleSystem) : localeCode;
    applyRadioSelection(languageOptions_, currentLocale_, languageRow_);
}

void SettingsPage::setThemeMode(common::Theme::Mode mode) {
    currentThemeMode_ = mode;
    applyRadioSelection(themeOptions_, static_cast<int>(mode), themeRow_);
}

void SettingsPage::setModbusSettings(const ModbusSettingsSnapshot& settings) {
    if (!timeoutSpin_ || !retryEnableSwitch_ || !retryCountSpin_ || !retryIntervalSpin_) {
        return;
    }
    {
        const QSignalBlocker b1(timeoutSpin_);
        const QSignalBlocker b2(retryEnableSwitch_);
        const QSignalBlocker b3(retryCountSpin_);
        const QSignalBlocker b4(retryIntervalSpin_);
        timeoutSpin_->setValue(settings.timeoutMs);
        retryEnableSwitch_->setChecked(settings.retryEnabled);
        retryCountSpin_->setValue(settings.retryCount);
        retryIntervalSpin_->setValue(settings.retryIntervalMs);
        if (unresponsiveThresholdSpin_) {
            const QSignalBlocker b5(unresponsiveThresholdSpin_);
            unresponsiveThresholdSpin_->setValue(settings.unresponsiveThreshold);
        }
        if (pollFrameSampleRateSpin_) {
            const QSignalBlocker b6(pollFrameSampleRateSpin_);
            pollFrameSampleRateSpin_->setValue(settings.pollFrameSampleRate);
        }
    }
    updateRetryInputsEnabled();
    setAddressBase(settings.addressBase);
    updateModbusSummary();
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
    updateModbusSummary();
}

void SettingsPage::setAutoCheckUpdate(bool enabled) {
    if (aboutUpdateView_) {
        aboutUpdateView_->setAutoCheckUpdate(enabled);
    }
}

void SettingsPage::setUpdateChannel(core::update::UpdateChannel channel) {
    if (aboutUpdateView_) {
        aboutUpdateView_->setUpdateChannel(channel);
    }
}

void SettingsPage::setUpdateState(const application::UpdateInlineState& state) {
    if (aboutUpdateView_) {
        aboutUpdateView_->setUpdateState(state);
    }
}

void SettingsPage::setUpdateIndicatorVisible(bool visible) {
    if (aboutRow_) {
        aboutRow_->setBadgeVisible(visible);
    }
}

void SettingsPage::setLogLevel(int spdlogLevel) {
    currentLogLevel_ = normalizeLogLevel(spdlogLevel);
    applyRadioSelection(logLevelOptions_, currentLogLevel_, diagnosticsRow_);
}

void SettingsPage::setAppVersion(const QString& version) {
    appVersion_ = version;
    if (aboutUpdateView_) {
        aboutUpdateView_->setAppVersion(version);
    }
    if (aboutRow_) {
        const QString display = appVersion_.trimmed().isEmpty() ? QStringLiteral("0.0.0") : appVersion_.trimmed();
        aboutRow_->setSummaryText(QStringLiteral("v%1").arg(display));
    }
}

void SettingsPage::emitModbusSettings() {
    emit modbusSettingsChanged(timeoutSpin_->value(),
                               retryCountSpin_->value(),
                               retryIntervalSpin_->value(),
                               retryEnableSwitch_->isChecked());
}

void SettingsPage::updateRetryInputsEnabled() {
    const bool enabled = retryEnableSwitch_ && retryEnableSwitch_->isChecked();
    if (retryCountSpin_) {
        retryCountSpin_->setEnabled(enabled);
    }
    if (retryIntervalSpin_) {
        retryIntervalSpin_->setEnabled(enabled);
    }
}

void SettingsPage::updateModbusSummary() {
    if (!modbusRow_ || !timeoutSpin_ || !retryEnableSwitch_ || !retryCountSpin_ || !addressBaseCombo_) {
        return;
    }
    const QString retrySummary = retryEnableSwitch_->isChecked()
        ? tr("Retry %1").arg(retryCountSpin_->value())
        : tr("Retry Off");
    const QString baseText = addressBaseCombo_->currentText();
    modbusRow_->setSummaryText(tr("%1 ms · %2 · %3").arg(timeoutSpin_->value()).arg(retrySummary, baseText));
}

void SettingsPage::retranslateUi() {
    retranslateHomeAndModbus();
    retranslateRadioPagesAndDisclaimer();
    if (aboutUpdateView_) {
        aboutUpdateView_->retranslateUi();
    }
    setLanguage(currentLocale_);
    setThemeMode(currentThemeMode_);
    setLogLevel(currentLogLevel_);
    setAppVersion(appVersion_);
    updateModbusSummary();
    updateHeader();
}

void SettingsPage::retranslateHomeAndModbus() {
    generalHeaderLabel_->setText(tr("General & Connection"));
    otherHeaderLabel_->setText(tr("Other"));

    languageRow_->setTitle(tr("Language"));
    themeRow_->setTitle(tr("Theme"));
    modbusRow_->setTitle(tr("Modbus Defaults"));
    diagnosticsRow_->setTitle(tr("Diagnostics & Logs"));
    disclaimerRow_->setTitle(widgets::DisclaimerDialog::disclaimerTitleText());
    aboutRow_->setTitle(tr("About & Updates"));

    timeoutRow_->setTitle(tr("Request Timeout (ms)"));
    retryEnableRow_->setTitle(tr("Enable Retry"));
    retryCountRow_->setTitle(tr("Retry Count"));
    retryIntervalRow_->setTitle(tr("Retry Interval (ms)"));
    addressBaseRow_->setTitle(tr("Address Base"));
    {
        const QSignalBlocker blocker(addressBaseCombo_);
        addressBaseCombo_->setItemText(0, tr("0-Based (Offset)"));
        addressBaseCombo_->setItemText(1, tr("1-Based (PLC Address)"));
    }
    modbusAdvancedHeaderLabel_->setText(tr("Advanced"));
    unresponsiveThresholdRow_->setTitle(tr("Unresponsive Threshold"));
    unresponsiveThresholdRow_->setSubtitle(tr("Consecutive timeouts before closing connection (0 = disabled)"));
    pollFrameSampleRateRow_->setTitle(tr("Poll Frame Sample Rate"));
    pollFrameSampleRateRow_->setSubtitle(tr("Log 1 of every N polling cycles (1 = log all)"));

    logLevelHeaderLabel_->setText(tr("Log Level"));
    openLogFolderRow_->setTitle(tr("Open Log Folder"));
    openConfigFolderRow_->setTitle(tr("Open Config Folder"));
    resetWindowLayoutRow_->setTitle(tr("Reset Window Layout"));
}

void SettingsPage::retranslateRadioPagesAndDisclaimer() {
    const auto& langs = application::LanguageCoordinator::supportedLanguages();
    for (size_t i = 0; i < languageOptions_.size() && i < langs.size(); ++i) {
        const QString label = (langs[i].code == QLatin1StringView(config::App::kLocaleSystem))
            ? tr("Follow System")
            : QString::fromUtf8(langs[i].nativeName);
        languageOptions_[i].label = label;
        languageOptions_[i].row->setTitle(label);
    }

    const std::array<QString, 3> themeLabels = {tr("Auto"), tr("Light"), tr("Dark")};
    for (size_t i = 0; i < themeOptions_.size() && i < themeLabels.size(); ++i) {
        themeOptions_[i].label = themeLabels[i];
        themeOptions_[i].row->setTitle(themeLabels[i]);
    }

    const std::array<QString, 4> logLabels = {tr("Debug"), tr("Info"), tr("Warning"), tr("Error")};
    for (size_t i = 0; i < logLevelOptions_.size() && i < logLabels.size(); ++i) {
        logLevelOptions_[i].label = logLabels[i];
        logLevelOptions_[i].row->setTitle(logLabels[i]);
    }

    disclaimerBodyLabel_->setText(widgets::DisclaimerDialog::disclaimerBodyText());
    disclaimerLearnMoreRow_->setTitle(widgets::DisclaimerDialog::learnMoreText());
    disclaimerLearnMoreRow_->setSubtitle(widgets::DisclaimerDialog::repositoryUrl());
}

void SettingsPage::applyThemeStyles() {
    const QPalette pal = palette();
    const QColor textColor = pal.color(QPalette::WindowText);
    const QColor hoverColor = common::theme_ui::rowHoverColor(pal);

    if (backButton_) {
        backButton_->setIcon(common::loadIcon(common::AppIcon::ArrowLeft, textColor, 18));
        backButton_->setStyleSheet(QStringLiteral(
            "QToolButton { background: transparent; border: none; border-radius: 6px; padding: 4px; } "
            "QToolButton:hover { background-color: rgba(%1, %2, %3, %4); }")
            .arg(hoverColor.red()).arg(hoverColor.green()).arg(hoverColor.blue()).arg(hoverColor.alpha()));
    }
}

void SettingsPage::changeEvent(QEvent* event) {
    if (event->type() == QEvent::PaletteChange) {
        applyThemeStyles();
    }
    QWidget::changeEvent(event);
}

} // namespace ui::views::settings
