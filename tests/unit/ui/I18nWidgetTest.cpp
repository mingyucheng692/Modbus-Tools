// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include <gtest/gtest.h>

#include "../../../ui/widgets/SerialConnectionWidget.h"
#include "../../../ui/widgets/TcpConnectionWidget.h"
#include "../../../ui/views/settings/SettingsPage.h"
#include "../../../ui/views/settings/SettingsSectionWidgets.h"
#include "../../../ui/widgets/DisclaimerDialog.h"
#include "../../../ui/widgets/modbus/ModbusTelemetryWidget.h"
#include "../../../ui/widgets/modbus/ModbusWorkbenchWidget.h"
#include "../../../ui/views/modbus/ModbusPage.h"
#include "../../../ui/application/modbus/ModbusPagePresenter.h"
#include "../../../ui/application/modbus/ModbusSessionPresenter.h"
#include "../../../core/modbus/session/SessionTypes.h"
#include "../../../ui/MainWindow.h"
#include "../../../ui/common/ThemeController.h"
#include "../../../infra/platform/PathResolver.h"
#include "../../mocks/MockModbusPageView.h"
#include "../../mocks/UiTestDoubles.h"

#include <QApplication>
#include <QTemporaryDir>
#include <QToolButton>
#include <QSignalSpy>
#include <QtTest/QTest>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>
#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QSet>
#include <QTranslator>

namespace {

class ScopedTranslator final {
public:
    explicit ScopedTranslator(const QString& fileName)
    {
        const QDir appDir(QCoreApplication::applicationDirPath());
        const QStringList candidates{
            QStringLiteral(":/i18n/%1").arg(fileName),
            appDir.filePath(fileName),
            appDir.filePath(QStringLiteral("../%1").arg(fileName)),
            appDir.filePath(QStringLiteral("../../translations/%1").arg(fileName)),
            appDir.filePath(QStringLiteral("../../../translations/%1").arg(fileName))
        };

        for (const QString& candidate : candidates) {
            if (translator_.load(candidate)) {
                loaded_ = true;
                qApp->installTranslator(&translator_);
                break;
            }
        }
    }

    ~ScopedTranslator()
    {
        if (loaded_) {
            qApp->removeTranslator(&translator_);
        }
    }

    [[nodiscard]] bool isLoaded() const
    {
        return loaded_;
    }

private:
    QTranslator translator_;
    bool loaded_ = false;
};

void sendLanguageChange(QWidget& widget)
{
    QEvent languageChangeEvent(QEvent::LanguageChange);
    QApplication::sendEvent(&widget, &languageChangeEvent);
}

} // namespace

TEST(I18nWidgets, TcpConnectionWidget_RetranslateHostLabel)
{
    tests::mocks::FakeSettingsService settingsService;
    ui::widgets::TcpConnectionWidget widget(ui::widgets::TcpRole::Client, &settingsService);

    auto* hostLabel = widget.findChild<QLabel*>(QStringLiteral("hostLabel"));
    // The host label is not an object-named child, verify via text
    QString originalText;
    for (auto* label : widget.findChildren<QLabel*>()) {
        if (label->text() == QStringLiteral("Host:")) {
            originalText = label->text();
            break;
        }
    }
    EXPECT_EQ(originalText, QStringLiteral("Host:"));

    ScopedTranslator translator(QStringLiteral("Modbus-Tools_zh_CN.qm"));
    ASSERT_TRUE(translator.isLoaded());

    sendLanguageChange(widget);

    bool foundTranslated = false;
    for (auto* label : widget.findChildren<QLabel*>()) {
        if (label->text() != QStringLiteral("Host:")) {
            foundTranslated = true;
            break;
        }
    }
    EXPECT_TRUE(foundTranslated);
}

TEST(I18nWidgets, SerialConnectionConfigParsingUsesStableOptionValuesAfterLanguageChange)
{
    tests::mocks::FakeSettingsService settingsService;
    settingsService.values_.insert(QStringLiteral("serial/test/baudRate"), 38400);
    settingsService.values_.insert(QStringLiteral("serial/test/dataBits"), QStringLiteral("8"));
    settingsService.values_.insert(QStringLiteral("serial/test/parity"), QStringLiteral("even"));
    settingsService.values_.insert(QStringLiteral("serial/test/stopBits"), QStringLiteral("2"));
    settingsService.values_.insert(QStringLiteral("serial/test/flowControl"), QStringLiteral("rts_cts"));

    ui::widgets::SerialConnectionWidget widget(&settingsService);
    widget.setSettingsGroup(QStringLiteral("serial/test"));

    ScopedTranslator translator(QStringLiteral("Modbus-Tools_zh_CN.qm"));
    ASSERT_TRUE(translator.isLoaded());

    sendLanguageChange(widget);

    const io::SerialConfig config = widget.getConfig();
    EXPECT_EQ(config.baudRate, 38400);
    EXPECT_EQ(config.dataBits, 8);
    EXPECT_EQ(config.parity, QSerialPort::EvenParity);
    EXPECT_EQ(config.stopBits, QSerialPort::TwoStop);
    EXPECT_EQ(config.flowControl, QSerialPort::HardwareControl);
}

TEST(I18nWidgets, TcpConnectionWidget_SupportsIntermediateStates)
{
    tests::mocks::FakeSettingsService settingsService;
    ui::widgets::TcpConnectionWidget widget(ui::widgets::TcpRole::Client, &settingsService);

    widget.setDisplayState(ui::widgets::TcpConnectionWidget::DisplayState::Connecting);
    bool foundConnectingLabel = false;
    for (auto* label : widget.findChildren<QLabel*>()) {
        if (label->text() == QStringLiteral("Connecting")) {
            foundConnectingLabel = true;
            break;
        }
    }
    EXPECT_TRUE(foundConnectingLabel);

    widget.setDisplayState(ui::widgets::TcpConnectionWidget::DisplayState::Disconnecting);
    bool foundDisconnectingLabel = false;
    for (auto* label : widget.findChildren<QLabel*>()) {
        if (label->text() == QStringLiteral("Disconnecting")) {
            foundDisconnectingLabel = true;
            break;
        }
    }
    EXPECT_TRUE(foundDisconnectingLabel);
}

TEST(I18nWidgets, SerialConnectionWidget_SupportsIntermediateStates)
{
    tests::mocks::FakeSettingsService settingsService;
    ui::widgets::SerialConnectionWidget widget(&settingsService);

    widget.setDisplayState(ui::widgets::SerialConnectionWidget::DisplayState::Connecting);
    bool foundConnectingLabel = false;
    for (auto* label : widget.findChildren<QLabel*>()) {
        if (label->text() == QStringLiteral("Connecting")) {
            foundConnectingLabel = true;
            break;
        }
    }
    EXPECT_TRUE(foundConnectingLabel);

    widget.setDisplayState(ui::widgets::SerialConnectionWidget::DisplayState::Disconnecting);
    bool foundDisconnectingLabel = false;
    for (auto* label : widget.findChildren<QLabel*>()) {
        if (label->text() == QStringLiteral("Disconnecting")) {
            foundDisconnectingLabel = true;
            break;
        }
    }
    EXPECT_TRUE(foundDisconnectingLabel);
}

TEST(I18nWidgets, ModbusTelemetryWidgetRetranslatesWithoutCrash)
{
    ui::widgets::modbus::ModbusTelemetryWidget widget;

    ScopedTranslator translator(QStringLiteral("Modbus-Tools_zh_CN.qm"));
    ASSERT_TRUE(translator.isLoaded());

    EXPECT_NO_THROW(sendLanguageChange(widget));
}

TEST(I18nWidgets, ModbusWorkbenchWidgetRetranslate)
{
    tests::mocks::FakeSettingsService settingsService;
    ui::widgets::modbus::ModbusWorkbenchWidget widget(&settingsService);

    // 1. In default English locale, verify no QGroupBox title contains a single unescaped '&'.
    const auto initialGroupBoxes = widget.findChildren<QGroupBox*>();
    ASSERT_FALSE(initialGroupBoxes.isEmpty());
    for (auto* gb : initialGroupBoxes) {
        QString stripped = gb->title();
        stripped.replace(QStringLiteral("&&"), QString());
        EXPECT_FALSE(stripped.contains(QLatin1Char('&')))
            << "QGroupBox title contains single unescaped '&': " << gb->title().toStdString();
    }

    auto* fcCombo = widget.findChild<QComboBox*>(QStringLiteral("workbenchFcCombo"));
    ASSERT_NE(fcCombo, nullptr);
    EXPECT_EQ(fcCombo->currentIndex(), 2);
    EXPECT_EQ(fcCombo->itemText(0), QStringLiteral("0x01 Read Coils"));
    EXPECT_EQ(fcCombo->itemText(2), QStringLiteral("0x03 Read Holding Registers"));

    auto* addrBaseCombo = widget.findChild<QComboBox*>(QStringLiteral("workbenchAddrBaseCombo"));
    ASSERT_NE(addrBaseCombo, nullptr);
    EXPECT_EQ(addrBaseCombo->itemText(0), QStringLiteral("0-Based"));
    EXPECT_EQ(addrBaseCombo->itemText(1), QStringLiteral("1-Based"));

    // 2. In Chinese locale, verify titles, labels, buttons, and combo items are translated.
    ScopedTranslator translator(QStringLiteral("Modbus-Tools_zh_CN.qm"));
    ASSERT_TRUE(translator.isLoaded());

    sendLanguageChange(widget);

    QSet<QString> groupTitles;
    for (auto* gb : widget.findChildren<QGroupBox*>()) {
        groupTitles.insert(gb->title());
    }
    EXPECT_TRUE(groupTitles.contains(QStringLiteral("寻址与参数")));
    EXPECT_TRUE(groupTitles.contains(QStringLiteral("执行与轮询")));

    QSet<QString> labelTexts;
    for (auto* lbl : widget.findChildren<QLabel*>()) {
        labelTexts.insert(lbl->text());
    }
    EXPECT_TRUE(labelTexts.contains(QStringLiteral("功能码:")));
    EXPECT_TRUE(labelTexts.contains(QStringLiteral("起始地址:")));
    EXPECT_TRUE(labelTexts.contains(QStringLiteral("从站号 (0-247):")));
    EXPECT_TRUE(labelTexts.contains(QStringLiteral("数量:")));

    QSet<QString> buttonTexts;
    for (auto* btn : widget.findChildren<QPushButton*>()) {
        buttonTexts.insert(btn->text());
    }
    EXPECT_TRUE(buttonTexts.contains(QStringLiteral("执行 (F5)")));
    EXPECT_TRUE(buttonTexts.contains(QStringLiteral("标准模式")));
    EXPECT_TRUE(buttonTexts.contains(QStringLiteral("原始报文")));

    EXPECT_EQ(fcCombo->currentIndex(), 2);
    EXPECT_EQ(fcCombo->itemText(0), QStringLiteral("0x01 读线圈"));
    EXPECT_EQ(fcCombo->itemText(2), QStringLiteral("0x03 读保持寄存器"));
    EXPECT_EQ(fcCombo->itemData(0, Qt::ToolTipRole).toString(), QStringLiteral("0x01 Read Coils"));
    EXPECT_EQ(fcCombo->itemData(2, Qt::ToolTipRole).toString(), QStringLiteral("0x03 Read Holding Registers"));

    EXPECT_EQ(addrBaseCombo->itemText(0), QStringLiteral("0-Based (偏移寻址)"));
    EXPECT_EQ(addrBaseCombo->itemText(1), QStringLiteral("1-Based (常规寻址)"));
}

TEST(I18nWidgets, ModbusPage_RetranslateProtocolLabel)
{
    tests::mocks::FakeSettingsService settingsService;
    ui::views::modbus::ModbusPage page(&settingsService);

    auto* protoLabel = page.protocolLabel();
    ASSERT_NE(protoLabel, nullptr);
    EXPECT_EQ(protoLabel->text(), QStringLiteral("Protocol:"));

    ScopedTranslator translator(QStringLiteral("Modbus-Tools_zh_CN.qm"));
    ASSERT_TRUE(translator.isLoaded());

    sendLanguageChange(page);

    EXPECT_EQ(protoLabel->text(), QStringLiteral("协议:"));
}

TEST(I18nWidgets, ModbusPage_StatusBannerAndProtocolComboGuard)
{
    tests::mocks::FakeSettingsService settingsService;
    ui::views::modbus::ModbusPage page(&settingsService);

    auto* banner = page.statusBannerLabel();
    auto* combo = page.protocolCombo();
    ASSERT_NE(banner, nullptr);
    ASSERT_NE(combo, nullptr);

    EXPECT_TRUE(banner->isHidden());
    EXPECT_TRUE(combo->isEnabled());

    page.showStatusMessage(QStringLiteral("Device not connected"), true);
    EXPECT_FALSE(banner->isHidden());
    EXPECT_EQ(banner->text(), QStringLiteral("Device not connected"));

    page.showStatusMessage(QString(), false);
    EXPECT_TRUE(banner->isHidden());

    ui::application::modbus::ExecutionGuardState locked;
    locked.protocolSwitchEnabled = false;
    page.setExecutionGuards(locked);
    EXPECT_FALSE(combo->isEnabled());

    ui::application::modbus::ExecutionGuardState unlocked;
    unlocked.protocolSwitchEnabled = true;
    page.setExecutionGuards(unlocked);
    EXPECT_TRUE(combo->isEnabled());
}

TEST(I18nWidgets, ModbusPage_StatusBannerDismissClearsOnProtocolSwitchAndAdaptsDarkPalette) {
    tests::mocks::FakeSettingsService settingsService;
    ui::views::modbus::ModbusPage page(&settingsService);

    auto* banner = page.statusBannerLabel();
    auto* closeBtn = page.statusBannerCloseButton();
    auto* bannerFrame = page.findChild<QFrame*>(QStringLiteral("modbusStatusBannerWidget"));
    ASSERT_NE(banner, nullptr);
    ASSERT_NE(closeBtn, nullptr);
    ASSERT_NE(bannerFrame, nullptr);

    // Dismiss via close button
    page.showStatusMessage(QStringLiteral("Timed out"), true);
    EXPECT_FALSE(banner->isHidden());
    closeBtn->click();
    EXPECT_TRUE(banner->isHidden());

    // Protocol switch clears stale banner
    page.showStatusMessage(QStringLiteral("Old TCP error"), true);
    EXPECT_FALSE(banner->isHidden());
    page.setProtocolType(::modbus::parser::ProtocolType::Rtu);
    EXPECT_TRUE(banner->isHidden());

    // Dark palette adapts banner stylesheet colors
    QPalette darkPal = page.palette();
    darkPal.setColor(QPalette::Window, QColor(0x1E, 0x1E, 0x1E));
    page.setPalette(darkPal);
    page.showStatusMessage(QStringLiteral("Dark error"), true);
    QCoreApplication::processEvents();
    EXPECT_TRUE(bannerFrame->styleSheet().contains(QStringLiteral("#3b1c20")));
    EXPECT_TRUE(bannerFrame->styleSheet().contains(QStringLiteral("#ffb4ab")));
}

TEST(I18nWidgets, ModbusPage_SessionConnectionLostAlertShowsStatusBannerWithoutModal) {
    tests::mocks::FakeSettingsService settingsService;
    ui::views::modbus::ModbusPage page(&settingsService);
    auto* presenter = new ui::application::modbus::ModbusPagePresenter(
        &page, ::modbus::base::ModbusMode::TCP, &page);
    page.bindPresenter(presenter);

    auto* banner = page.statusBannerLabel();
    ASSERT_NE(banner, nullptr);
    EXPECT_TRUE(banner->isHidden());

    emit presenter->sessionConnectionLostAlert();
    EXPECT_FALSE(banner->isHidden());
    EXPECT_EQ(banner->text(), QStringLiteral("Connection lost. Connection was closed."));
}

TEST(I18nWidgets, DisclaimerDialog_RetranslatesAcrossThreeLocales)
{
    ui::widgets::DisclaimerDialog dialog;
    auto hasButtonText = [&](const QString& expected) {
        for (auto* btn : dialog.findChildren<QPushButton*>()) {
            if (btn->text() == expected) return true;
        }
        return false;
    };

    auto* titleLabel = dialog.findChild<QLabel*>(QStringLiteral("disclaimerTitleLabel"));
    ASSERT_NE(titleLabel, nullptr);

    dialog.applyLanguage(QStringLiteral("en_US"));
    EXPECT_EQ(dialog.currentLanguage(), QStringLiteral("en_US"));
    EXPECT_EQ(titleLabel->text(), QStringLiteral("Disclaimer"));
    EXPECT_TRUE(hasButtonText(QStringLiteral("Agree")));

    dialog.applyLanguage(QStringLiteral("zh_CN"));
    EXPECT_EQ(dialog.currentLanguage(), QStringLiteral("zh_CN"));
    EXPECT_EQ(titleLabel->text(), QStringLiteral("免责声明"));
    EXPECT_TRUE(hasButtonText(QStringLiteral("同意并继续")));

    dialog.applyLanguage(QStringLiteral("zh_TW"));
    EXPECT_EQ(dialog.currentLanguage(), QStringLiteral("zh_TW"));
    EXPECT_EQ(titleLabel->text(), QStringLiteral("免責聲明"));
    EXPECT_TRUE(hasButtonText(QStringLiteral("同意並繼續")));

    dialog.applyLanguage(QStringLiteral("en_US"));
    EXPECT_TRUE(hasButtonText(QStringLiteral("Agree")));
}

TEST(I18nWidgets, DisclaimerDialog_FirstLaunchGatesAcceptAndTracksUserLanguageChoice)
{
    ui::widgets::DisclaimerDialog dialog;
    auto* checkbox = dialog.findChild<QCheckBox*>(QStringLiteral("disclaimerAcknowledgeCheckBox"));
    auto* acceptBtn = dialog.findChild<QPushButton*>(QStringLiteral("disclaimerAcceptButton"));
    auto* combo = dialog.findChild<QComboBox*>(QStringLiteral("disclaimerLanguageCombo"));
    ASSERT_NE(checkbox, nullptr);
    ASSERT_NE(acceptBtn, nullptr);
    ASSERT_NE(combo, nullptr);

    EXPECT_FALSE(checkbox->isChecked());
    EXPECT_FALSE(acceptBtn->isEnabled());
    EXPECT_FALSE(dialog.chosenLocale().has_value());
    EXPECT_EQ(combo->findData(QStringLiteral("system")), -1);

    checkbox->setChecked(true);
    EXPECT_TRUE(acceptBtn->isEnabled());

    const QString targetLocale = (dialog.currentLanguage() == QStringLiteral("zh_TW"))
        ? QStringLiteral("en_US")
        : QStringLiteral("zh_TW");
    const int targetIdx = combo->findData(targetLocale);
    ASSERT_GE(targetIdx, 0);
    combo->setCurrentIndex(targetIdx);

    EXPECT_EQ(dialog.currentLanguage(), targetLocale);
    ASSERT_TRUE(dialog.chosenLocale().has_value());
    EXPECT_EQ(*dialog.chosenLocale(), targetLocale);

    // Queued LanguageChange from qApp translator must not clobber local selection.
    ScopedTranslator translator(QStringLiteral("Modbus-Tools_zh_CN.qm"));
    ASSERT_TRUE(translator.isLoaded());
    QEvent langEvent(QEvent::LanguageChange);
    QCoreApplication::sendEvent(&dialog, &langEvent);
    EXPECT_EQ(dialog.currentLanguage(), targetLocale);
    if (targetLocale == QStringLiteral("en_US")) {
        EXPECT_EQ(acceptBtn->text(), QStringLiteral("Agree"));
    } else {
        EXPECT_EQ(acceptBtn->text(), QStringLiteral("同意並繼續"));
    }
}

TEST(I18nWidgets, SettingsPage_DisclaimerSubpageDisplaysLocalizedSsotContentWithoutModal)
{
    ScopedTranslator translator(QStringLiteral("Modbus-Tools_zh_CN.qm"));
    ASSERT_TRUE(translator.isLoaded());

    ui::views::settings::SettingsPage page;
    page.retranslateUi();

    auto* disclaimerRow = page.findChild<ui::views::settings::SettingsItemRow*>(QStringLiteral("settingsDisclaimerRow"));
    auto* disclaimerBody = page.findChild<QLabel*>(QStringLiteral("settingsDisclaimerBodyLabel"));
    auto* learnMoreRow = page.findChild<ui::views::settings::SettingsItemRow*>(QStringLiteral("settingsDisclaimerLearnMoreRow"));
    ASSERT_NE(disclaimerRow, nullptr);
    ASSERT_NE(disclaimerBody, nullptr);
    ASSERT_NE(learnMoreRow, nullptr);

    disclaimerRow->resize(320, 48);
    QTest::mouseClick(disclaimerRow, Qt::LeftButton);
    EXPECT_EQ(disclaimerBody->text(), ui::widgets::DisclaimerDialog::disclaimerBodyText());

    QSignalSpy urlSpy(&page, &ui::views::settings::SettingsPage::openExternalUrlRequested);
    learnMoreRow->resize(320, 48);
    QTest::mouseClick(learnMoreRow, Qt::LeftButton);
    ASSERT_EQ(urlSpy.count(), 1);
    EXPECT_EQ(urlSpy.takeFirst().at(0).toString(), ui::widgets::DisclaimerDialog::repositoryUrl());
}

TEST(I18nWidgets, DisclaimerDialog_SsotStaticAccessorsMatchDialogContent)
{
    ScopedTranslator translator(QStringLiteral("Modbus-Tools_zh_CN.qm"));
    ASSERT_TRUE(translator.isLoaded());

    ui::widgets::DisclaimerDialog dialog;
    dialog.applyLanguage(QStringLiteral("zh_CN"));

    auto* titleLabel = dialog.findChild<QLabel*>(QStringLiteral("disclaimerTitleLabel"));
    ASSERT_NE(titleLabel, nullptr);
    EXPECT_EQ(ui::widgets::DisclaimerDialog::disclaimerTitleText(), titleLabel->text());
    EXPECT_FALSE(ui::widgets::DisclaimerDialog::disclaimerBodyText().isEmpty());
    EXPECT_FALSE(ui::widgets::DisclaimerDialog::learnMoreText().isEmpty());
    EXPECT_EQ(ui::widgets::DisclaimerDialog::repositoryUrl(),
              QStringLiteral("https://github.com/mingyucheng692/Modbus-Tools"));
}

TEST(I18nWidgets, MainWindow_RetranslateUiUpdatesThemeToggleTooltip)
{
    QTemporaryDir sandbox;
    ASSERT_TRUE(sandbox.isValid());
    infra::platform::PathResolver resolver(sandbox.path());
    tests::mocks::FakeSettingsService settings;
    settings.setValue(QStringLiteral("app/disclaimerAccepted"), true);
    settings.setValue(QStringLiteral("app/autoCheckUpdate"), false);
    settings.setValue(QStringLiteral("app/language"), QStringLiteral("en_US"));
    ui::common::ThemeController theme(settings);
    ui::MainWindow window(&settings, &theme, resolver);

    auto* themeBtn = window.findChild<QToolButton*>(QStringLiteral("sidebarThemeButton"));
    ASSERT_NE(themeBtn, nullptr);
    EXPECT_EQ(themeBtn->toolTip(), QStringLiteral("Theme: Auto"));

    ScopedTranslator translator(QStringLiteral("Modbus-Tools_zh_CN.qm"));
    ASSERT_TRUE(translator.isLoaded());
    static_cast<ui::application::IMainWindowView&>(window).retranslateUi(QStringLiteral("zh_CN"));
    EXPECT_EQ(themeBtn->toolTip(), QStringLiteral("主题：自动"));
}

TEST(I18nWidgets, ModbusPagePresenter_ExceptionCodeTranslatesUnderClassContext)
{
    ScopedTranslator translator(QStringLiteral("Modbus-Tools_zh_CN.qm"));
    ASSERT_TRUE(translator.isLoaded());

    const auto resp = ::modbus::session::ModbusResponse::Error(
        ::modbus::base::ModbusError::ExceptionResponse,
        QString(),
        1,
        ::modbus::base::ExceptionCode::IllegalDataAddress);
    EXPECT_EQ(ui::application::modbus::ModbusPagePresenter::formatModbusError(resp),
              QStringLiteral("Modbus 异常：非法数据地址 (0x02)"));
}

TEST(I18nWidgets, SettingsPageAndAboutUpdateView_RetranslateAcrossZhCnAndZhTw)
{
    auto verifyLocale = [](const QString& qmFile,
                           const QString& expectedSettingsTitle,
                           const QString& expectedLangTitle,
                           const QString& expectedCheckBtn,
                           const QString& expectedReleaseNotesHeader) {
        ScopedTranslator translator(qmFile);
        ASSERT_TRUE(translator.isLoaded());

        ui::views::settings::SettingsPage page;
        page.retranslateUi();

        auto* pageTitle = page.findChild<QLabel*>(QStringLiteral("settingsPageTitleLabel"));
        auto* langRow = page.findChild<ui::views::settings::SettingsItemRow*>(QStringLiteral("settingsLanguageRow"));
        auto* langTitle = langRow ? langRow->findChild<QLabel*>(QStringLiteral("settingsRowTitleLabel")) : nullptr;
        auto* checkBtn = page.findChild<QPushButton*>(QStringLiteral("aboutCheckUpdatesBtn"));
        auto* notesHeader = page.findChild<QLabel*>(QStringLiteral("aboutReleaseNotesHeaderLabel"));
        ASSERT_NE(pageTitle, nullptr);
        ASSERT_NE(langTitle, nullptr);
        ASSERT_NE(checkBtn, nullptr);
        ASSERT_NE(notesHeader, nullptr);

        EXPECT_EQ(pageTitle->text(), expectedSettingsTitle);
        EXPECT_EQ(langTitle->text(), expectedLangTitle);
        EXPECT_EQ(checkBtn->text(), expectedCheckBtn);
        EXPECT_EQ(notesHeader->text(), expectedReleaseNotesHeader);
    };

    verifyLocale(QStringLiteral("Modbus-Tools_zh_CN.qm"),
                 QStringLiteral("设置"),
                 QStringLiteral("语言"),
                 QStringLiteral("检查更新"),
                 QStringLiteral("更新日志："));
    verifyLocale(QStringLiteral("Modbus-Tools_zh_TW.qm"),
                 QStringLiteral("設定"),
                 QStringLiteral("語言"),
                 QStringLiteral("檢查更新"),
                 QStringLiteral("更新日誌："));
}



