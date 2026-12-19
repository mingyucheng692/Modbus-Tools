// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "shell/MainWindowPageBuilder.h"

#include "common/SettingsKeys.h"
#include "infra/config/ISettingsService.h"
#include "views/serial/SerialPage.h"
#include "views/network/NetworkPage.h"
#include "views/modbus/ModbusPage.h"
#include "application/modbus/ModbusPagePresenter.h"
#include "views/analyzer/FrameAnalyzerView.h"
#include "views/tools/UtilitiesView.h"

#include <QStackedWidget>

namespace ui {

int MainWindowPages::indexFor(MainPage page) const {
    return pageIndexByNavigationRow[static_cast<std::size_t>(page)];
}

MainWindowPages buildMainWindowPages(infra::config::ISettingsService* settingsService,
                                     QStackedWidget* stackedWidget,
                                     QWidget* owner) {
    MainWindowPages pages;

    ::modbus::base::ModbusMode initialMode = ::modbus::base::ModbusMode::TCP;
    if (settingsService) {
        const QString saved = settingsService->value(
            QString::fromLatin1(core::common::settings_keys::kModbusProtocol)).toString().trimmed().toLower();
        if (saved == QLatin1String("rtu")) {
            initialMode = ::modbus::base::ModbusMode::RTU;
        } else if (saved == QLatin1String("ascii")) {
            initialMode = ::modbus::base::ModbusMode::ASCII;
        }
    }

    pages.modbusView = new views::modbus::ModbusPage(settingsService, owner);
    auto* modbusPresenter = new application::modbus::ModbusPagePresenter(
        pages.modbusView, initialMode, pages.modbusView);
    pages.modbusView->bindPresenter(modbusPresenter);
    pages.pageIndexByNavigationRow[static_cast<std::size_t>(MainPage::Modbus)] =
        stackedWidget->addWidget(pages.modbusView);

    pages.networkPage = new views::network::NetworkPage(settingsService, owner);
    pages.pageIndexByNavigationRow[static_cast<std::size_t>(MainPage::Network)] =
        stackedWidget->addWidget(pages.networkPage);

    pages.serialPage = new views::serial::SerialPage(settingsService, owner);
    pages.pageIndexByNavigationRow[static_cast<std::size_t>(MainPage::Serial)] =
        stackedWidget->addWidget(pages.serialPage);

    pages.frameAnalyzer = new views::analyzer::FrameAnalyzerView(settingsService, owner);
    pages.pageIndexByNavigationRow[static_cast<std::size_t>(MainPage::FrameAnalyzer)] =
        stackedWidget->addWidget(pages.frameAnalyzer);

    pages.utilities = new views::tools::UtilitiesView(settingsService, owner);
    pages.pageIndexByNavigationRow[static_cast<std::size_t>(MainPage::Utilities)] =
        stackedWidget->addWidget(pages.utilities);

    return pages;
}

} // namespace ui
