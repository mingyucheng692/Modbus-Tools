// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "ModbusFrameBuilderWidget.h"
#include "application/tools/FrameBuilderPresenter.h"
#include "common/FlowLayout.h"
#include "common/ThemeUi.h"

#include <QAbstractItemView>
#include <QClipboard>
#include <QComboBox>
#include <QCursor>
#include <QEvent>
#include <QFontDatabase>
#include <QFrame>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QResizeEvent>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStyledItemDelegate>
#include <QTableWidget>
#include <QToolTip>
#include <QVBoxLayout>
#include <algorithm>

namespace ui::views::converter {

namespace {

namespace fb = ::modbus::analyzer::frame_builder;

constexpr int kParamTwoColEnterWidth = 580;
constexpr int kLayoutWrapHysteresisPx = 24;
constexpr int kActionsRowPaddingPx = 28;
constexpr int kAddressBasePopupRole = Qt::UserRole + 1;

class AddressBasePopupDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void initStyleOption(QStyleOptionViewItem* option, const QModelIndex& index) const override {
        QStyledItemDelegate::initStyleOption(option, index);
        const QString popupText = index.data(kAddressBasePopupRole).toString();
        if (!popupText.isEmpty()) {
            option->text = popupText;
        }
    }
};

class AddressBaseComboBox final : public QComboBox {
public:
    explicit AddressBaseComboBox(QWidget* parent = nullptr)
        : QComboBox(parent) {
        setItemDelegate(new AddressBasePopupDelegate(this));
    }

    void showPopup() override {
        if (view()) {
            int maxPopupWidth = 0;
            const QFontMetrics fm(view()->font());
            for (int i = 0; i < count(); ++i) {
                QString text = itemData(i, kAddressBasePopupRole).toString();
                if (text.isEmpty()) {
                    text = itemText(i);
                }
                maxPopupWidth = std::max(maxPopupWidth, fm.horizontalAdvance(text));
            }
            view()->setMinimumWidth(std::max(width(), maxPopupWidth + 40));
        }
        QComboBox::showPopup();
    }
};

QLabel* createSectionHeader(const QString& text, QWidget* parent) {
    auto* label = new QLabel(text, parent);
    QFont headerFont = label->font();
    headerFont.setBold(true);
    label->setFont(headerFont);
    return label;
}

QFrame* createSectionDivider(QWidget* parent) {
    auto* divider = new QFrame(parent);
    divider->setFrameShape(QFrame::HLine);
    divider->setFrameShadow(QFrame::Plain);
    return divider;
}

} // namespace

ModbusFrameBuilderWidget::ModbusFrameBuilderWidget(infra::config::ISettingsService* settingsService, QWidget* parent)
    : QWidget(parent),
      presenter_(new application::tools::FrameBuilderPresenter(this)) {
    presenter_->setSettingsService(settingsService);
    connect(presenter_, &application::tools::FrameBuilderPresenter::frameBuilt,
            this, &ModbusFrameBuilderWidget::onFrameBuilt);

    setupUi();
    applyThemeStyles();
    applySettingsFromPresenter();
    updateFormVisibility();
    (void)presenter_->buildNow(buildRequest());
}

void ModbusFrameBuilderWidget::setupUi() {
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(0, 8, 0, 4);
    mainLayout->setSpacing(10);

    setupParameterSection(mainLayout);
    mainLayout->addWidget(createSectionDivider(this));
    setupOutputSection(mainLayout);

    assignControlObjectNames();
    functionCombo_->setCurrentIndex(2);
    connectSignals();
    updateAdaptiveLayout();
}

void ModbusFrameBuilderWidget::setupParameterSection(QVBoxLayout* mainLayout) {
    paramTitleLabel_ = createSectionHeader(tr("Frame Parameters"), this);
    mainLayout->addWidget(paramTitleLabel_);

    paramGridLayout_ = new QGridLayout();
    paramGridLayout_->setContentsMargins(0, 0, 0, 0);
    paramGridLayout_->setHorizontalSpacing(10);
    paramGridLayout_->setVerticalSpacing(6);

    auto makeParamLabel = [this](const QString& text) -> QLabel* {
        auto* label = new QLabel(text, this);
        label->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);
        return label;
    };

    protocolLabel_ = makeParamLabel(tr("Protocol:"));
    protocolCombo_ = new QComboBox(this);
    protocolCombo_->addItem(QStringLiteral("Modbus RTU"), 0);
    protocolCombo_->addItem(QStringLiteral("Modbus TCP"), 1);
    protocolCombo_->addItem(QStringLiteral("Modbus ASCII"), 2);
    protocolCombo_->setMinimumHeight(28);
    protocolCombo_->setMaximumWidth(180);

    slaveIdLabel_ = makeParamLabel(tr("Slave ID:"));
    slaveIdEdit_ = new QLineEdit(QStringLiteral("1"), this);
    slaveIdEdit_->setPlaceholderText(tr("1 - 247"));
    slaveIdEdit_->setMinimumHeight(28);
    slaveIdEdit_->setMinimumWidth(80);
    slaveIdEdit_->setMaximumWidth(120);

    functionLabel_ = makeParamLabel(tr("Function Code:"));
    functionCombo_ = new QComboBox(this);
    functionCombo_->setMinimumHeight(28);
    functionCombo_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    functionCombo_->setMinimumContentsLength(14);
    functionCombo_->setMinimumWidth(160);
    functionCombo_->setMaximumWidth(480);
    for (const auto fc : {::modbus::base::FunctionCode::ReadCoils,
                          ::modbus::base::FunctionCode::ReadDiscreteInputs,
                          ::modbus::base::FunctionCode::ReadHoldingRegisters,
                          ::modbus::base::FunctionCode::ReadInputRegisters,
                          ::modbus::base::FunctionCode::WriteSingleCoil,
                          ::modbus::base::FunctionCode::WriteSingleRegister,
                          ::modbus::base::FunctionCode::WriteMultipleCoils,
                          ::modbus::base::FunctionCode::WriteMultipleRegisters}) {
        functionCombo_->addItem(fb::formatFunctionCodeName(fc), static_cast<int>(fc));
    }

    addressBaseLabel_ = makeParamLabel(tr("Address Base:"));
    addressBaseCombo_ = new AddressBaseComboBox(this);
    addressBaseCombo_->setMinimumHeight(28);
    addressBaseCombo_->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    addressBaseCombo_->setMinimumWidth(96);
    addressBaseCombo_->setMaximumWidth(150);
    addressBaseCombo_->addItem(tr("0-Based"), static_cast<int>(::modbus::address::AddressBase::Offset0Based));
    addressBaseCombo_->addItem(tr("1-Based"), static_cast<int>(::modbus::address::AddressBase::PlcAddress1Based));
    addressBaseCombo_->setItemData(0, tr("0-Based (PDU: 0-65535)"), kAddressBasePopupRole);
    addressBaseCombo_->setItemData(0, tr("0-Based (PDU: 0-65535)"), Qt::ToolTipRole);
    addressBaseCombo_->setItemData(1, tr("1-Based (PLC: 1-65536)"), kAddressBasePopupRole);
    addressBaseCombo_->setItemData(1, tr("1-Based (PLC: 1-65536)"), Qt::ToolTipRole);

    addressLabel_ = makeParamLabel(tr("Start Address:"));
    addressEdit_ = new QLineEdit(QStringLiteral("0x0000"), this);
    addressEdit_->setPlaceholderText(tr("e.g. 0, 0x001F"));
    addressEdit_->setMinimumHeight(28);
    addressEdit_->setMinimumWidth(140);
    addressEdit_->setMaximumWidth(480);

    quantityLabel_ = makeParamLabel(tr("Quantity:"));
    quantitySpin_ = new QSpinBox(this);
    quantitySpin_->setRange(1, 125);
    quantitySpin_->setValue(2);
    quantitySpin_->setButtonSymbols(QAbstractSpinBox::NoButtons);
    quantitySpin_->setAlignment(Qt::AlignCenter);
    quantitySpin_->setMinimumHeight(28);
    quantitySpin_->setMinimumWidth(72);
    quantitySpin_->setMaximumWidth(110);

    writeDataLabel_ = makeParamLabel(tr("Write Data:"));
    writeDataEdit_ = new QLineEdit(this);
    writeDataEdit_->setPlaceholderText(tr("e.g. 0001 0002 or 1, 2"));
    writeDataEdit_->setMinimumHeight(28);
    writeDataEdit_->setMinimumWidth(160);
    writeDataEdit_->setMaximumWidth(480);

    dataFormatLabel_ = makeParamLabel(tr("Data Format:"));
    dataFormatCombo_ = new QComboBox(this);
    dataFormatCombo_->addItem(tr("Hex"), 0);
    dataFormatCombo_->addItem(tr("Decimal"), 1);
    dataFormatCombo_->addItem(tr("Binary"), 2);
    dataFormatCombo_->setMinimumHeight(28);
    dataFormatCombo_->setMaximumWidth(140);

    twoColParamGrid_ = false;
    applyResponsiveParamGrid(true);
    mainLayout->addLayout(paramGridLayout_);
}

void ModbusFrameBuilderWidget::setupOutputSection(QVBoxLayout* mainLayout) {
    outputTitleLabel_ = createSectionHeader(tr("Generated Frame"), this);
    mainLayout->addWidget(outputTitleLabel_);

    auto* hexRow = new QHBoxLayout();
    hexRow->setSpacing(8);
    hexOutputLabel_ = new QLabel(tr("Full Frame Hex:"), this);
    hexOutputEdit_ = new QLineEdit(this);
    hexOutputEdit_->setReadOnly(true);
    hexOutputEdit_->setMinimumHeight(28);
    QFont monoFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    monoFont.setWeight(QFont::Medium);
    hexOutputEdit_->setFont(monoFont);
    hexRow->addWidget(hexOutputLabel_);
    hexRow->addWidget(hexOutputEdit_, 1);
    mainLayout->addLayout(hexRow);

    errorLabel_ = new QLabel(this);
    errorLabel_->setWordWrap(true);
    errorLabel_->setVisible(false);
    mainLayout->addWidget(errorLabel_);

    breakdownTable_ = new QTableWidget(this);
    breakdownTable_->setColumnCount(3);
    breakdownTable_->setHorizontalHeaderLabels({tr("Field"), tr("Hex"), tr("Description")});
    breakdownTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    breakdownTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    breakdownTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    breakdownTable_->setAlternatingRowColors(true);
    breakdownTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    breakdownTable_->setSelectionMode(QAbstractItemView::SingleSelection);
    breakdownTable_->verticalHeader()->setVisible(false);
    breakdownTable_->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    breakdownTable_->setShowGrid(false);
    breakdownTable_->setMinimumHeight(140);
    mainLayout->addWidget(breakdownTable_, 1);

    setupActionsBar(mainLayout);
}

void ModbusFrameBuilderWidget::setupActionsBar(QVBoxLayout* mainLayout) {
    actionsGridLayout_ = new QGridLayout();
    actionsGridLayout_->setContentsMargins(0, 0, 0, 0);
    actionsGridLayout_->setHorizontalSpacing(8);
    actionsGridLayout_->setVerticalSpacing(6);
    actionsGridLayout_->setColumnStretch(0, 1);
    actionsGridLayout_->setColumnStretch(1, 0);

    copyButtonsContainer_ = new QWidget(this);
    copyButtonsContainer_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    auto* copyFlow = new common::FlowLayout(copyButtonsContainer_, 0, 6, 6);
    auto makeBtn = [this](const QString& text) -> QPushButton* {
        auto* btn = new QPushButton(text, copyButtonsContainer_);
        btn->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
        btn->setMinimumHeight(28);
        return btn;
    };

    copySpacedBtn_ = makeBtn(tr("Copy Hex (spaced)"));
    copyCompactBtn_ = makeBtn(tr("Copy Hex (compact)"));
    copyCArrayBtn_ = makeBtn(tr("Copy C array"));
    copyFlow->addWidget(copySpacedBtn_);
    copyFlow->addWidget(copyCompactBtn_);
    copyFlow->addWidget(copyCArrayBtn_);

    inspectAnalyzerBtn_ = new QPushButton(tr("Inspect in Analyzer"), this);
    inspectAnalyzerBtn_->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    inspectAnalyzerBtn_->setMinimumHeight(28);

    actionsGridLayout_->addWidget(copyButtonsContainer_, 0, 0, 1, 1);
    actionsGridLayout_->addWidget(inspectAnalyzerBtn_, 0, 1, 1, 1, Qt::AlignRight | Qt::AlignVCenter);
    mainLayout->addLayout(actionsGridLayout_);
}

void ModbusFrameBuilderWidget::assignControlObjectNames() {
    protocolCombo_->setObjectName(QStringLiteral("builderProtocol"));
    slaveIdEdit_->setObjectName(QStringLiteral("builderSlaveId"));
    functionCombo_->setObjectName(QStringLiteral("builderFunction"));
    addressBaseCombo_->setObjectName(QStringLiteral("builderAddressBase"));
    addressEdit_->setObjectName(QStringLiteral("builderAddress"));
    quantitySpin_->setObjectName(QStringLiteral("builderQuantity"));
    writeDataEdit_->setObjectName(QStringLiteral("builderWriteData"));
    dataFormatCombo_->setObjectName(QStringLiteral("builderDataFormat"));
    hexOutputEdit_->setObjectName(QStringLiteral("builderOutput"));
    errorLabel_->setObjectName(QStringLiteral("builderError"));
    inspectAnalyzerBtn_->setObjectName(QStringLiteral("builderInspect"));
    copySpacedBtn_->setObjectName(QStringLiteral("builderCopySpaced"));
    copyCompactBtn_->setObjectName(QStringLiteral("builderCopyCompact"));
    copyCArrayBtn_->setObjectName(QStringLiteral("builderCopyCArray"));
}

void ModbusFrameBuilderWidget::connectSignals() {
    connect(protocolCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &ModbusFrameBuilderWidget::onProtocolChanged);
    connect(functionCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &ModbusFrameBuilderWidget::onFunctionCodeChanged);
    connect(addressBaseCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &ModbusFrameBuilderWidget::onAddressBaseComboChanged);
    connect(dataFormatCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &ModbusFrameBuilderWidget::onParameterChanged);

    connect(slaveIdEdit_, &QLineEdit::textChanged, this, &ModbusFrameBuilderWidget::onParameterChanged);
    connect(addressEdit_, &QLineEdit::textChanged, this, &ModbusFrameBuilderWidget::onParameterChanged);
    connect(writeDataEdit_, &QLineEdit::textChanged, this, &ModbusFrameBuilderWidget::onParameterChanged);
    connect(quantitySpin_, QOverload<int>::of(&QSpinBox::valueChanged),
            this, &ModbusFrameBuilderWidget::onParameterChanged);

    connect(copySpacedBtn_, &QPushButton::clicked, this, &ModbusFrameBuilderWidget::onCopySpacedHexClicked);
    connect(copyCompactBtn_, &QPushButton::clicked, this, &ModbusFrameBuilderWidget::onCopyCompactHexClicked);
    connect(copyCArrayBtn_, &QPushButton::clicked, this, &ModbusFrameBuilderWidget::onCopyCArrayClicked);
    connect(inspectAnalyzerBtn_, &QPushButton::clicked, this, &ModbusFrameBuilderWidget::onInspectInAnalyzerClicked);
}

void ModbusFrameBuilderWidget::applyResponsiveParamGrid(bool twoColumns) {
    if (!paramGridLayout_ || twoColumns == twoColParamGrid_) return;
    twoColParamGrid_ = twoColumns;

    for (QWidget* w : QList<QWidget*>{protocolLabel_, protocolCombo_, slaveIdLabel_, slaveIdEdit_,
                                      functionLabel_, functionCombo_, addressBaseLabel_, addressBaseCombo_,
                                      addressLabel_, addressEdit_, quantityLabel_, quantitySpin_,
                                      writeDataLabel_, writeDataEdit_, dataFormatLabel_, dataFormatCombo_}) {
        paramGridLayout_->removeWidget(w);
    }

    if (twoColumns) {
        paramGridLayout_->addWidget(protocolLabel_, 0, 0);
        paramGridLayout_->addWidget(protocolCombo_, 0, 1, Qt::AlignLeft | Qt::AlignVCenter);
        paramGridLayout_->addWidget(slaveIdLabel_, 0, 2);
        paramGridLayout_->addWidget(slaveIdEdit_, 0, 3, Qt::AlignLeft | Qt::AlignVCenter);
        paramGridLayout_->addWidget(functionLabel_, 1, 0);
        paramGridLayout_->addWidget(functionCombo_, 1, 1);
        paramGridLayout_->addWidget(addressBaseLabel_, 1, 2);
        paramGridLayout_->addWidget(addressBaseCombo_, 1, 3, Qt::AlignLeft | Qt::AlignVCenter);
        paramGridLayout_->addWidget(addressLabel_, 2, 0);
        paramGridLayout_->addWidget(addressEdit_, 2, 1);
        paramGridLayout_->addWidget(quantityLabel_, 2, 2);
        paramGridLayout_->addWidget(quantitySpin_, 2, 3, Qt::AlignLeft | Qt::AlignVCenter);
        paramGridLayout_->addWidget(writeDataLabel_, 3, 0);
        paramGridLayout_->addWidget(writeDataEdit_, 3, 1);
        paramGridLayout_->addWidget(dataFormatLabel_, 3, 2);
        paramGridLayout_->addWidget(dataFormatCombo_, 3, 3, Qt::AlignLeft | Qt::AlignVCenter);
        paramGridLayout_->setColumnStretch(1, 1);
        paramGridLayout_->setColumnStretch(3, 1);
        paramGridLayout_->setColumnStretch(4, 0);
    } else {
        const QList<QPair<QWidget*, QWidget*>> rows{
            {protocolLabel_, protocolCombo_}, {slaveIdLabel_, slaveIdEdit_},
            {functionLabel_, functionCombo_}, {addressBaseLabel_, addressBaseCombo_},
            {addressLabel_, addressEdit_}, {quantityLabel_, quantitySpin_},
            {writeDataLabel_, writeDataEdit_}, {dataFormatLabel_, dataFormatCombo_},
        };
        for (int r = 0; r < rows.size(); ++r) {
            paramGridLayout_->addWidget(rows[r].first, r, 0);
            const bool boundedWidth = (rows[r].second == protocolCombo_ || rows[r].second == slaveIdEdit_ ||
                                       rows[r].second == addressBaseCombo_ || rows[r].second == quantitySpin_ ||
                                       rows[r].second == dataFormatCombo_);
            if (boundedWidth) {
                paramGridLayout_->addWidget(rows[r].second, r, 1, Qt::AlignLeft | Qt::AlignVCenter);
            } else {
                paramGridLayout_->addWidget(rows[r].second, r, 1);
            }
        }
        paramGridLayout_->setColumnStretch(1, 1);
        paramGridLayout_->setColumnStretch(3, 0);
        paramGridLayout_->setColumnStretch(4, 0);
    }
}

void ModbusFrameBuilderWidget::applyResponsiveActionsBar(bool compactActions) {
    if (!actionsGridLayout_ || !copyButtonsContainer_ || !inspectAnalyzerBtn_) return;
    if (compactActions == compactActionsBar_) return;
    compactActionsBar_ = compactActions;

    actionsGridLayout_->removeWidget(copyButtonsContainer_);
    actionsGridLayout_->removeWidget(inspectAnalyzerBtn_);
    if (compactActions) {
        actionsGridLayout_->addWidget(copyButtonsContainer_, 0, 0, 1, 2);
        actionsGridLayout_->addWidget(inspectAnalyzerBtn_, 1, 0, 1, 2, Qt::AlignRight | Qt::AlignVCenter);
    } else {
        actionsGridLayout_->addWidget(copyButtonsContainer_, 0, 0, 1, 1);
        actionsGridLayout_->addWidget(inspectAnalyzerBtn_, 0, 1, 1, 1, Qt::AlignRight | Qt::AlignVCenter);
    }
}

void ModbusFrameBuilderWidget::updateAdaptiveLayout() {
    const int w = width();
    if (w <= 0) return;

    const bool nextTwoCol = twoColParamGrid_
        ? (w >= kParamTwoColEnterWidth - kLayoutWrapHysteresisPx)
        : (w >= kParamTwoColEnterWidth);
    applyResponsiveParamGrid(nextTwoCol);

    if (copyButtonsContainer_ && inspectAnalyzerBtn_) {
        const int copyNeeded = copyButtonsContainer_->sizeHint().width();
        const int totalNeeded = copyNeeded + inspectAnalyzerBtn_->sizeHint().width() + kActionsRowPaddingPx;
        const bool nextCompactActions = compactActionsBar_
            ? (w < totalNeeded + kLayoutWrapHysteresisPx)
            : (w < totalNeeded);
        applyResponsiveActionsBar(nextCompactActions);
    }
}

void ModbusFrameBuilderWidget::applyThemeStyles() {
    const QPalette& pal = palette();
    const QString neutralStyle = common::theme_ui::neutralActionStyleSheet(pal);
    for (QPushButton* btn : {copySpacedBtn_, copyCompactBtn_, copyCArrayBtn_}) {
        if (btn) btn->setStyleSheet(neutralStyle);
    }
    if (inspectAnalyzerBtn_) {
        inspectAnalyzerBtn_->setStyleSheet(common::theme_ui::primaryActionStyleSheet(pal));
    }
    if (errorLabel_) {
        errorLabel_->setStyleSheet(common::theme_ui::errorBannerStyleSheet(pal, QStringLiteral("QLabel")));
    }
}

void ModbusFrameBuilderWidget::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    updateAdaptiveLayout();
}

void ModbusFrameBuilderWidget::changeEvent(QEvent* event) {
    if (event->type() == QEvent::LanguageChange) {
        retranslateUi();
    } else if (event->type() == QEvent::PaletteChange) {
        applyThemeStyles();
    }
    QWidget::changeEvent(event);
}

void ModbusFrameBuilderWidget::retranslateUi() {
    if (paramTitleLabel_) paramTitleLabel_->setText(tr("Frame Parameters"));
    if (protocolLabel_) protocolLabel_->setText(tr("Protocol:"));
    if (functionLabel_) functionLabel_->setText(tr("Function Code:"));
    if (addressBaseLabel_) addressBaseLabel_->setText(tr("Address Base:"));
    if (addressLabel_) addressLabel_->setText(tr("Start Address:"));
    if (quantityLabel_) quantityLabel_->setText(tr("Quantity:"));
    if (writeDataLabel_) writeDataLabel_->setText(tr("Write Data:"));
    if (dataFormatLabel_) dataFormatLabel_->setText(tr("Data Format:"));
    if (outputTitleLabel_) outputTitleLabel_->setText(tr("Generated Frame"));
    if (hexOutputLabel_) hexOutputLabel_->setText(tr("Full Frame Hex:"));
    if (copySpacedBtn_) copySpacedBtn_->setText(tr("Copy Hex (spaced)"));
    if (copyCompactBtn_) copyCompactBtn_->setText(tr("Copy Hex (compact)"));
    if (copyCArrayBtn_) copyCArrayBtn_->setText(tr("Copy C array"));
    if (inspectAnalyzerBtn_) inspectAnalyzerBtn_->setText(tr("Inspect in Analyzer"));
    if (breakdownTable_) breakdownTable_->setHorizontalHeaderLabels({tr("Field"), tr("Hex"), tr("Description")});

    if (addressBaseCombo_) {
        const QSignalBlocker blocker(addressBaseCombo_);
        addressBaseCombo_->setItemText(0, tr("0-Based"));
        addressBaseCombo_->setItemText(1, tr("1-Based"));
        addressBaseCombo_->setItemData(0, tr("0-Based (PDU: 0-65535)"), kAddressBasePopupRole);
        addressBaseCombo_->setItemData(0, tr("0-Based (PDU: 0-65535)"), Qt::ToolTipRole);
        addressBaseCombo_->setItemData(1, tr("1-Based (PLC: 1-65536)"), kAddressBasePopupRole);
        addressBaseCombo_->setItemData(1, tr("1-Based (PLC: 1-65536)"), Qt::ToolTipRole);
    }
    if (dataFormatCombo_) {
        const QSignalBlocker blocker(dataFormatCombo_);
        dataFormatCombo_->setItemText(0, tr("Hex"));
        dataFormatCombo_->setItemText(1, tr("Decimal"));
        dataFormatCombo_->setItemText(2, tr("Binary"));
    }
    if (functionCombo_) {
        const QSignalBlocker blocker(functionCombo_);
        for (int i = 0; i < functionCombo_->count(); ++i) {
            const auto fc = static_cast<::modbus::base::FunctionCode>(functionCombo_->itemData(i).toInt());
            functionCombo_->setItemText(i, fb::formatFunctionCodeName(fc));
        }
    }

    updateFormVisibility();
    updateAdaptiveLayout();
    if (!presenter_->isRebuildPending()) (void)presenter_->buildNow(buildRequest());
}

void ModbusFrameBuilderWidget::onProtocolChanged(int /*index*/) {
    updateFormVisibility();
    onParameterChanged();
}

void ModbusFrameBuilderWidget::onFunctionCodeChanged(int /*index*/) {
    updateFormVisibility();
    const auto fc = static_cast<::modbus::base::FunctionCode>(functionCombo_->currentData().toInt());
    if (!isSyncing_ && writeDataEdit_ && fb::evaluateFormRules(fc).showWriteData) {
        const QString cur = writeDataEdit_->text().trimmed();
        const bool isDefaultSample = cur.isEmpty() || cur == QLatin1String("0001 0002") ||
                                     cur == QLatin1String("ON") || cur == QLatin1String("0001") ||
                                     cur == QLatin1String("1 0");
        if (isDefaultSample && !fb::buildFrame(buildRequest()).isValid) {
            const QSignalBlocker blocker(writeDataEdit_);
            if (fc == ::modbus::base::FunctionCode::WriteSingleCoil) {
                writeDataEdit_->setText(QStringLiteral("ON"));
            } else if (fc == ::modbus::base::FunctionCode::WriteSingleRegister) {
                writeDataEdit_->setText(QStringLiteral("0001"));
            } else if (fc == ::modbus::base::FunctionCode::WriteMultipleCoils) {
                const int qty = quantitySpin_ ? quantitySpin_->value() : 2;
                QStringList bits;
                for (int i = 0; i < qty; ++i) bits << QString::number((i + 1) % 2);
                writeDataEdit_->setText(dataFormatCombo_ && dataFormatCombo_->currentIndex() == 0
                                            ? QStringLiteral("03")
                                            : bits.join(QLatin1Char(' ')));
            } else if (fc == ::modbus::base::FunctionCode::WriteMultipleRegisters) {
                writeDataEdit_->setText(QStringLiteral("0001 0002"));
            }
        }
    }
    onParameterChanged();
}

void ModbusFrameBuilderWidget::onAddressBaseComboChanged(int /*index*/) {
    if (isSyncing_ || !addressBaseCombo_ || !addressEdit_) return;
    const auto newBase = static_cast<::modbus::address::AddressBase>(addressBaseCombo_->currentData().toInt());
    if (newBase == currentAddressBase_) return;
    const QString converted = ::modbus::address::convertAddressBaseDisplay(
        addressEdit_->text(), currentAddressBase_, newBase);
    currentAddressBase_ = newBase;
    {
        const QSignalBlocker blocker(addressEdit_);
        addressEdit_->setText(converted);
    }
    onParameterChanged();
    emit addressBaseChanged(newBase);
}

void ModbusFrameBuilderWidget::updateAddressBase(::modbus::address::AddressBase base) {
    if (!addressBaseCombo_ || !addressEdit_ || base == currentAddressBase_) return;
    const QString converted = ::modbus::address::convertAddressBaseDisplay(
        addressEdit_->text(), currentAddressBase_, base);
    currentAddressBase_ = base;
    isSyncing_ = true;
    const int idx = addressBaseCombo_->findData(static_cast<int>(base));
    if (idx >= 0) addressBaseCombo_->setCurrentIndex(idx);
    addressEdit_->setText(converted);
    isSyncing_ = false;
    updateAddressBaseHints();
    presenter_->saveSettings({
        protocolCombo_->currentIndex(), slaveIdEdit_->text(), functionCombo_->currentIndex(),
        addressBaseCombo_->currentIndex(), addressEdit_->text(), quantitySpin_->value(),
        writeDataEdit_->text(), dataFormatCombo_->currentIndex()
    });
    presenter_->scheduleRebuild(buildRequest());
}

void ModbusFrameBuilderWidget::onParameterChanged() {
    if (isSyncing_) return;
    updateAddressBaseHints();
    presenter_->saveSettings({
        protocolCombo_->currentIndex(), slaveIdEdit_->text(), functionCombo_->currentIndex(),
        addressBaseCombo_->currentIndex(), addressEdit_->text(), quantitySpin_->value(),
        writeDataEdit_->text(), dataFormatCombo_->currentIndex()
    });
    hexOutputEdit_->clear();
    breakdownTable_->setRowCount(0);
    setActionButtonsEnabled(false);
    presenter_->scheduleRebuild(buildRequest());
}

void ModbusFrameBuilderWidget::updateAddressBaseHints() {
    if (!addressBaseCombo_) return;
    const QString popupText = addressBaseCombo_->currentData(kAddressBasePopupRole).toString();
    addressBaseCombo_->setToolTip(popupText);
    const bool isOneBased =
        (addressBaseCombo_->currentData().toInt() == static_cast<int>(::modbus::address::AddressBase::PlcAddress1Based));
    if (addressEdit_) {
        addressEdit_->setPlaceholderText(isOneBased ? tr("e.g. 1, 0x0001, 40001") : tr("e.g. 0, 0x001F"));
    }
}

void ModbusFrameBuilderWidget::updateFormVisibility() {
    const bool isTcp = protocolCombo_ && (protocolCombo_->currentIndex() == 1);
    if (slaveIdLabel_) slaveIdLabel_->setText(isTcp ? tr("Unit ID:") : tr("Slave ID:"));
    if (slaveIdEdit_) slaveIdEdit_->setPlaceholderText(isTcp ? tr("1 - 255") : tr("1 - 247"));
    updateAddressBaseHints();

    const auto fc = functionCombo_
        ? static_cast<::modbus::base::FunctionCode>(functionCombo_->currentData().toInt())
        : ::modbus::base::FunctionCode::ReadHoldingRegisters;
    const fb::FunctionFormRules rules = fb::evaluateFormRules(fc);

    if (quantityLabel_) quantityLabel_->setVisible(rules.showQuantity);
    if (quantitySpin_) {
        quantitySpin_->setVisible(rules.showQuantity);
        const QSignalBlocker blocker(quantitySpin_);
        quantitySpin_->setRange(rules.minQuantity, rules.maxQuantity);
    }
    if (writeDataLabel_) writeDataLabel_->setVisible(rules.showWriteData);
    if (writeDataEdit_) {
        writeDataEdit_->setVisible(rules.showWriteData);
        if (fc == ::modbus::base::FunctionCode::WriteSingleCoil) {
            writeDataEdit_->setPlaceholderText(tr("e.g. ON, OFF, 1, 0, or FF00"));
        } else if (fc == ::modbus::base::FunctionCode::WriteSingleRegister) {
            writeDataEdit_->setPlaceholderText(tr("e.g. 1234 or 0x1234"));
        } else if (fc == ::modbus::base::FunctionCode::WriteMultipleCoils) {
            writeDataEdit_->setPlaceholderText(tr("e.g. 1 0 1 1 (matching quantity)"));
        } else {
            writeDataEdit_->setPlaceholderText(tr("e.g. 0001 0002 or 1, 2"));
        }
    }
    if (dataFormatLabel_) dataFormatLabel_->setVisible(rules.showWriteData);
    if (dataFormatCombo_) dataFormatCombo_->setVisible(rules.showWriteData);
}

void ModbusFrameBuilderWidget::setActionButtonsEnabled(bool enabled) {
    copySpacedBtn_->setEnabled(enabled);
    copyCompactBtn_->setEnabled(enabled);
    copyCArrayBtn_->setEnabled(enabled);
    inspectAnalyzerBtn_->setEnabled(enabled);
}

fb::FrameBuildRequest ModbusFrameBuilderWidget::buildRequest() const {
    return {
        static_cast<::modbus::base::ModbusMode>(protocolCombo_->currentIndex()),
        slaveIdEdit_->text(),
        static_cast<::modbus::base::FunctionCode>(functionCombo_->currentData().toInt()),
        static_cast<::modbus::address::AddressBase>(addressBaseCombo_->currentData().toInt()),
        addressEdit_->text(),
        quantitySpin_->value(),
        writeDataEdit_->text(),
        dataFormatCombo_->currentIndex()
    };
}

void ModbusFrameBuilderWidget::onFrameBuilt(const fb::FrameBuildOutput& output) {
    if (!output.isValid) {
        errorLabel_->setText(output.errorMessage);
        errorLabel_->setVisible(true);
        hexOutputEdit_->clear();
        breakdownTable_->setRowCount(0);
        setActionButtonsEnabled(false);
        return;
    }
    errorLabel_->setVisible(false);
    hexOutputEdit_->setText(output.spacedHex);
    setActionButtonsEnabled(true);
    renderFieldRows(output.fieldRows);
}

void ModbusFrameBuilderWidget::renderFieldRows(const QVector<fb::FrameFieldRow>& rows) {
    breakdownTable_->setRowCount(0);
    const QFont fixedFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    for (const fb::FrameFieldRow& r : rows) {
        const int idx = breakdownTable_->rowCount();
        breakdownTable_->insertRow(idx);
        auto makeItem = [](const QString& text) -> QTableWidgetItem* {
            auto* item = new QTableWidgetItem(text);
            item->setFlags(item->flags() & ~Qt::ItemIsEditable);
            return item;
        };
        breakdownTable_->setItem(idx, 0, makeItem(r.field));
        auto* hexItem = makeItem(r.hex);
        hexItem->setFont(fixedFont);
        breakdownTable_->setItem(idx, 1, hexItem);
        breakdownTable_->setItem(idx, 2, makeItem(r.description));
    }
}

void ModbusFrameBuilderWidget::onCopySpacedHexClicked() {
    if (!presenter_->hasValidFrame()) return;
    copyToClipboard(presenter_->formatHexCopy(true), tr("Spaced Hex copied to clipboard"));
}

void ModbusFrameBuilderWidget::onCopyCompactHexClicked() {
    if (!presenter_->hasValidFrame()) return;
    copyToClipboard(presenter_->formatHexCopy(false), tr("Compact Hex copied to clipboard"));
}

void ModbusFrameBuilderWidget::onCopyCArrayClicked() {
    if (!presenter_->hasValidFrame()) return;
    copyToClipboard(presenter_->formatCArrayCopy(), tr("C array declaration copied to clipboard"));
}

void ModbusFrameBuilderWidget::onInspectInAnalyzerClicked() {
    if (!presenter_->hasValidFrame()) return;
    emit inspectInAnalyzerRequested(presenter_->currentSpacedHex());
}

void ModbusFrameBuilderWidget::copyToClipboard(const QString& text, const QString& message) {
    if (auto* cb = QGuiApplication::clipboard()) cb->setText(text);
    emit frameCopied(text);
    if (isVisible()) QToolTip::showText(QCursor::pos(), message, this, {}, 1500);
}

void ModbusFrameBuilderWidget::applySettingsFromPresenter() {
    const auto snapshot = presenter_->loadSettings();
    isSyncing_ = true;
    if (snapshot.protocolIndex >= 0 && snapshot.protocolIndex < protocolCombo_->count()) {
        protocolCombo_->setCurrentIndex(snapshot.protocolIndex);
    }
    slaveIdEdit_->setText(snapshot.slaveIdText);
    if (snapshot.functionIndex >= 0 && snapshot.functionIndex < functionCombo_->count()) {
        functionCombo_->setCurrentIndex(snapshot.functionIndex);
    }
    if (snapshot.addressBaseIndex >= 0 && snapshot.addressBaseIndex < addressBaseCombo_->count()) {
        addressBaseCombo_->setCurrentIndex(snapshot.addressBaseIndex);
    }
    currentAddressBase_ = static_cast<::modbus::address::AddressBase>(addressBaseCombo_->currentData().toInt());
    addressEdit_->setText(snapshot.startAddressText);
    quantitySpin_->setValue(snapshot.quantity);
    writeDataEdit_->setText(snapshot.writeDataText);
    if (snapshot.dataFormatIndex >= 0 && snapshot.dataFormatIndex < dataFormatCombo_->count()) {
        dataFormatCombo_->setCurrentIndex(snapshot.dataFormatIndex);
    }
    isSyncing_ = false;
}

} // namespace ui::views::converter
