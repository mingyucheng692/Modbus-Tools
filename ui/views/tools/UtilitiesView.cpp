// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "UtilitiesView.h"
#include "Config.h"
#include "views/converter/Ieee754ConverterWidget.h"
#include "views/converter/ModbusFrameBuilderWidget.h"

#include <QEvent>
#include <QFrame>
#include <QScrollArea>
#include <QSizePolicy>
#include <QTabWidget>
#include <QVBoxLayout>

namespace ui::views::tools {

namespace {

QScrollArea* wrapTabPage(QWidget* content, QWidget* parent) {
    auto* scrollArea = new QScrollArea(parent);
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scrollArea->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    content->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    scrollArea->setWidget(content);
    return scrollArea;
}

} // namespace

UtilitiesView::UtilitiesView(infra::config::ISettingsService* settingsService, QWidget* parent)
    : QWidget(parent),
      settingsService_(settingsService) {
    setupUi();
}

void UtilitiesView::setupUi() {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(config::Ui::kPageOuterMarginPx,
                               config::Ui::kPageOuterMarginPx,
                               config::Ui::kPageOuterMarginPx,
                               config::Ui::kPageOuterMarginPx);
    layout->setSpacing(0);

    tabWidget_ = new QTabWidget(this);
    tabWidget_->setDocumentMode(true);

    ieee754Converter_ = new converter::Ieee754ConverterWidget(this);
    tabWidget_->addTab(wrapTabPage(ieee754Converter_, tabWidget_), tr("IEEE 754 Converter"));

    frameBuilder_ = new converter::ModbusFrameBuilderWidget(settingsService_, this);
    tabWidget_->addTab(frameBuilder_, tr("Frame Builder"));

    layout->addWidget(tabWidget_);

    connect(frameBuilder_, &converter::ModbusFrameBuilderWidget::inspectInAnalyzerRequested,
            this, &UtilitiesView::inspectInAnalyzerRequested);
    connect(frameBuilder_, &converter::ModbusFrameBuilderWidget::addressBaseChanged,
            this, &UtilitiesView::addressBaseChanged);
}

void UtilitiesView::updateAddressBase(::modbus::address::AddressBase base) {
    if (frameBuilder_) {
        frameBuilder_->updateAddressBase(base);
    }
}

void UtilitiesView::changeEvent(QEvent* event) {
    if (event->type() == QEvent::LanguageChange) {
        retranslateUi();
    }
    QWidget::changeEvent(event);
}

void UtilitiesView::retranslateUi() {
    if (tabWidget_) {
        tabWidget_->setTabText(0, tr("IEEE 754 Converter"));
        tabWidget_->setTabText(1, tr("Frame Builder"));
    }
}

} // namespace ui::views::tools
