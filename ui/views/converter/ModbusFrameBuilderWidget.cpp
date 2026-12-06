// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "ModbusFrameBuilderWidget.h"
#include "common/FlowLayout.h"
#include "common/ModbusDataHelper.h"
#include "common/SettingsKeys.h"
#include "common/ThemeUi.h"
#include "infra/config/ISettingsService.h"
#include "modbus/base/ModbusAduBuilder.h"
#include "modbus/base/ModbusEndianCodec.h"
#include "modbus/base/ModbusPduBuilder.h"

#include <QClipboard>
#include <QComboBox>
#include <QCoreApplication>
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
#include <QRegularExpressionValidator>
#include <QResizeEvent>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTableWidget>
#include <QTimer>
#include <QToolTip>
#include <QVBoxLayout>
#include <optional>

namespace ui::views::converter {

namespace {

constexpr int kParamTwoColEnterWidth = 660;
constexpr int kLayoutWrapHysteresisPx = 24;
constexpr int kActionsRowPaddingPx = 28;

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

// Unlike the traffic editor's permissive parsers, a builder must never discard
// invalid characters and silently turn a typo into a valid write request.
[[nodiscard]] std::optional<QByteArray> parseBuilderHex(const QString& input) {
    const QStringList tokens = input.split(QRegularExpression(QStringLiteral("[\\s,;]+")), Qt::SkipEmptyParts);
    if (tokens.isEmpty()) return std::nullopt;
    QString digits;
    for (QString token : tokens) {
        if (token.startsWith(QStringLiteral("0x"), Qt::CaseInsensitive)) token.remove(0, 2);
        if (!QRegularExpression(QStringLiteral("\\A[0-9a-fA-F]+\\z")).match(token).hasMatch()) {
            return std::nullopt;
        }
        if (token.size() % 2 != 0) token.prepend(QLatin1Char('0'));
        digits += token;
    }
    return QByteArray::fromHex(digits.toLatin1());
}

[[nodiscard]] std::optional<QByteArray> parseBuilderRegisters(const QString& input, int format, int count) {
    if (format == 0) {
        auto bytes = parseBuilderHex(input);
        if (bytes && count == 1 && bytes->size() == 1) bytes->prepend('\0');
        if (!bytes || bytes->size() != count * 2) return std::nullopt;
        return bytes;
    }
    if (format == 1) {
        bool ok = false;
        const QByteArray bytes = ui::common::data_helper::parseDecimalList(input, ok);
        if (!ok || bytes.size() != count * 2) return std::nullopt;
        return bytes;
    }
    if (format != 2 || !QRegularExpression(QStringLiteral("\\A[01\\s,;]+\\z")).match(input).hasMatch()) {
        return std::nullopt;
    }
    QString bits = input;
    bits.remove(QRegularExpression(QStringLiteral("[\\s,;]+")));
    // Registers are numbers in MSB-first order, NOT LSB-first coil bitmaps.
    if (count == 1 && !bits.isEmpty() && bits.size() <= 16) bits = bits.rightJustified(16, QLatin1Char('0'));
    if (bits.size() != count * 16) return std::nullopt;
    QByteArray bytes;
    for (int i = 0; i < bits.size(); i += 16) {
        modbus::base::appendBigEndian(bytes, static_cast<uint16_t>(bits.mid(i, 16).toUInt(nullptr, 2)));
    }
    return bytes;
}

QString formatFunctionCodeName(modbus::base::FunctionCode fc) {
    switch (fc) {
    case modbus::base::FunctionCode::ReadCoils:
        return QCoreApplication::translate("ui::views::converter::ModbusFrameBuilderWidget", "Read Coils (0x01)");
    case modbus::base::FunctionCode::ReadDiscreteInputs:
        return QCoreApplication::translate("ui::views::converter::ModbusFrameBuilderWidget", "Read Discrete Inputs (0x02)");
    case modbus::base::FunctionCode::ReadHoldingRegisters:
        return QCoreApplication::translate("ui::views::converter::ModbusFrameBuilderWidget", "Read Holding Registers (0x03)");
    case modbus::base::FunctionCode::ReadInputRegisters:
        return QCoreApplication::translate("ui::views::converter::ModbusFrameBuilderWidget", "Read Input Registers (0x04)");
    case modbus::base::FunctionCode::WriteSingleCoil:
        return QCoreApplication::translate("ui::views::converter::ModbusFrameBuilderWidget", "Write Single Coil (0x05)");
    case modbus::base::FunctionCode::WriteSingleRegister:
        return QCoreApplication::translate("ui::views::converter::ModbusFrameBuilderWidget", "Write Single Register (0x06)");
    case modbus::base::FunctionCode::WriteMultipleCoils:
        return QCoreApplication::translate("ui::views::converter::ModbusFrameBuilderWidget", "Write Multiple Coils (0x0F)");
    case modbus::base::FunctionCode::WriteMultipleRegisters:
        return QCoreApplication::translate("ui::views::converter::ModbusFrameBuilderWidget", "Write Multiple Registers (0x10)");
    default:
        return QStringLiteral("0x%1").arg(static_cast<int>(fc), 2, 16, QLatin1Char('0')).toUpper();
    }
}

QByteArray parseWriteMultipleCoilsPayload(const QString& rawText, int fmtIdx, int quantity) {
    QByteArray payload;
    if (fmtIdx == 0) {
        const auto bytes = parseBuilderHex(rawText);
        if (bytes && bytes->size() == (quantity + 7) / 8) payload = *bytes;
    } else if (fmtIdx == 1 || fmtIdx == 2) {
        QString bits;
        bool valid = true;
        if (fmtIdx == 1) {
            const auto tokens = rawText.split(QRegularExpression(QStringLiteral("[\\s,;]+")), Qt::SkipEmptyParts);
            for (const QString& token : tokens) {
                if (token != QStringLiteral("0") && token != QStringLiteral("1")) valid = false;
                bits += token;
            }
        } else {
            valid = QRegularExpression(QStringLiteral("\\A[01\\s,;]+\\z")).match(rawText).hasMatch();
            bits = rawText;
            bits.remove(QRegularExpression(QStringLiteral("[\\s,;]+")));
        }
        if (valid && bits.size() == quantity) payload = ui::common::data_helper::parseBinary(bits);
    }
    if (!payload.isEmpty() && quantity % 8 != 0) {
        // Unused high bits in the last coil byte must be zero on the wire.
        const auto mask = static_cast<uint8_t>((1U << (quantity % 8)) - 1U);
        payload[payload.size() - 1] = static_cast<char>(static_cast<uint8_t>(payload.back()) & mask);
    }
    return payload;
}

std::optional<QByteArray> resolveWritePayload(modbus::base::FunctionCode fc,
                                              int quantity,
                                              const QString& writeRawText,
                                              int fmtIdx,
                                              QString* errorMsg) {
    if (fc == modbus::base::FunctionCode::WriteSingleCoil) {
        const QString lower = writeRawText.toLower();
        if (lower == QStringLiteral("on") || lower == QStringLiteral("true") || lower == QStringLiteral("1")) {
            return QByteArray::fromHex("FF00");
        }
        if (lower == QStringLiteral("off") || lower == QStringLiteral("false") || lower == QStringLiteral("0")) {
            return QByteArray::fromHex("0000");
        }
        const auto bytes = parseBuilderRegisters(writeRawText, fmtIdx, 1);
        if (bytes && (*bytes == QByteArray::fromHex("FF00") || *bytes == QByteArray::fromHex("0000"))) {
            return *bytes;
        }
        if (errorMsg) {
            *errorMsg = ModbusFrameBuilderWidget::tr(
                "Invalid coil value. Use ON/OFF, 1/0, or FF00/0000 in the selected format.");
        }
        return std::nullopt;
    }
    if (fc == modbus::base::FunctionCode::WriteSingleRegister ||
        fc == modbus::base::FunctionCode::WriteMultipleRegisters) {
        const int count = (fc == modbus::base::FunctionCode::WriteSingleRegister) ? 1 : quantity;
        const auto bytes = parseBuilderRegisters(writeRawText, fmtIdx, count);
        if (!bytes) {
            if (errorMsg) {
                *errorMsg = ModbusFrameBuilderWidget::tr(
                    "Invalid register data or count. Use Hex bytes, Decimal values (0-65535), or 16 MSB-first bits per register.");
            }
            return std::nullopt;
        }
        return *bytes;
    }
    if (fc == modbus::base::FunctionCode::WriteMultipleCoils) {
        const QByteArray payload = parseWriteMultipleCoilsPayload(writeRawText, fmtIdx, quantity);
        if (payload.isEmpty()) {
            if (errorMsg) {
                *errorMsg = ModbusFrameBuilderWidget::tr(
                    "Invalid coil data or count. Use packed Hex bytes or one Decimal/Binary 0 or 1 per coil.");
            }
            return std::nullopt;
        }
        return payload;
    }
    return QByteArray();
}

void addBreakdownRow(QTableWidget* table, const QString& field, const QString& hex, const QString& desc) {
    const int row = table->rowCount();
    table->insertRow(row);

    auto* itemField = new QTableWidgetItem(field);
    itemField->setFlags(itemField->flags() & ~Qt::ItemIsEditable);
    table->setItem(row, 0, itemField);

    auto* itemHex = new QTableWidgetItem(hex);
    itemHex->setFlags(itemHex->flags() & ~Qt::ItemIsEditable);
    itemHex->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    table->setItem(row, 1, itemHex);

    auto* itemDesc = new QTableWidgetItem(desc);
    itemDesc->setFlags(itemDesc->flags() & ~Qt::ItemIsEditable);
    table->setItem(row, 2, itemDesc);
}

} // namespace

ModbusFrameBuilderWidget::ModbusFrameBuilderWidget(infra::config::ISettingsService* settingsService, QWidget* parent)
    : QWidget(parent),
      settingsService_(settingsService) {
    setupUi();
    applyThemeStyles();
    loadSettings();
    updateFormVisibility();
    rebuildFrame();
}

void ModbusFrameBuilderWidget::setupUi() {
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(12, 10, 12, 12);
    mainLayout->setSpacing(10);

    setupParameterSection(mainLayout);
    mainLayout->addWidget(createSectionDivider(this));
    setupOutputSection(mainLayout);

    assignControlObjectNames();
    functionCombo_->setCurrentIndex(2);
    rebuildTimer_ = new QTimer(this);
    rebuildTimer_->setSingleShot(true);
    rebuildTimer_->setInterval(0);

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

    protocolLabel_ = new QLabel(tr("Protocol:"), this);
    protocolCombo_ = new QComboBox(this);
    protocolCombo_->addItem(QStringLiteral("Modbus RTU"), 0);
    protocolCombo_->addItem(QStringLiteral("Modbus TCP"), 1);
    protocolCombo_->addItem(QStringLiteral("Modbus ASCII"), 2);
    protocolCombo_->setMinimumHeight(28);
    protocolCombo_->setMaximumWidth(180);

    slaveIdLabel_ = new QLabel(tr("Slave ID:"), this);
    slaveIdEdit_ = new QLineEdit(QStringLiteral("1"), this);
    slaveIdEdit_->setPlaceholderText(tr("1 - 247"));
    slaveIdEdit_->setMinimumHeight(28);
    slaveIdEdit_->setMinimumWidth(80);
    slaveIdEdit_->setMaximumWidth(120);

    functionLabel_ = new QLabel(tr("Function Code:"), this);
    functionCombo_ = new QComboBox(this);
    functionCombo_->setMinimumHeight(28);
    functionCombo_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    functionCombo_->setMinimumContentsLength(14);
    functionCombo_->setMinimumWidth(160);
    functionCombo_->setMaximumWidth(320);
    for (const auto fc : {modbus::base::FunctionCode::ReadCoils,
                          modbus::base::FunctionCode::ReadDiscreteInputs,
                          modbus::base::FunctionCode::ReadHoldingRegisters,
                          modbus::base::FunctionCode::ReadInputRegisters,
                          modbus::base::FunctionCode::WriteSingleCoil,
                          modbus::base::FunctionCode::WriteSingleRegister,
                          modbus::base::FunctionCode::WriteMultipleCoils,
                          modbus::base::FunctionCode::WriteMultipleRegisters}) {
        functionCombo_->addItem(formatFunctionCodeName(fc), static_cast<int>(fc));
    }

    addressBaseLabel_ = new QLabel(tr("Address Base:"), this);
    addressBaseCombo_ = new QComboBox(this);
    addressBaseCombo_->setMinimumHeight(28);
    addressBaseCombo_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    addressBaseCombo_->setMinimumContentsLength(12);
    addressBaseCombo_->setMinimumWidth(160);
    addressBaseCombo_->setMaximumWidth(280);
    addressBaseCombo_->addItem(tr("0-Based (PDU: 0-65535)"), static_cast<int>(modbus::address::AddressBase::Offset0Based));
    addressBaseCombo_->addItem(tr("1-Based (PLC: 1-65536)"), static_cast<int>(modbus::address::AddressBase::PlcAddress1Based));

    addressLabel_ = new QLabel(tr("Start Address:"), this);
    addressEdit_ = new QLineEdit(QStringLiteral("0x0000"), this);
    addressEdit_->setPlaceholderText(tr("e.g. 0, 0x0000, 40001"));
    addressEdit_->setMinimumHeight(28);
    addressEdit_->setMinimumWidth(140);
    addressEdit_->setMaximumWidth(280);

    quantityLabel_ = new QLabel(tr("Quantity:"), this);
    quantitySpin_ = new QSpinBox(this);
    quantitySpin_->setRange(1, 125);
    quantitySpin_->setValue(2);
    quantitySpin_->setButtonSymbols(QAbstractSpinBox::NoButtons);
    quantitySpin_->setAlignment(Qt::AlignCenter);
    quantitySpin_->setMinimumHeight(28);
    quantitySpin_->setMinimumWidth(72);
    quantitySpin_->setMaximumWidth(110);

    writeDataLabel_ = new QLabel(tr("Write Data:"), this);
    writeDataEdit_ = new QLineEdit(this);
    writeDataEdit_->setPlaceholderText(tr("e.g. 0001 0002 or 1, 2"));
    writeDataEdit_->setMinimumHeight(28);
    writeDataEdit_->setMinimumWidth(160);
    writeDataEdit_->setMaximumWidth(360);

    dataFormatLabel_ = new QLabel(tr("Data Format:"), this);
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
    breakdownTable_->setMinimumHeight(140);
    mainLayout->addWidget(breakdownTable_, 1);

    setupActionsBar(mainLayout);
}

void ModbusFrameBuilderWidget::setupActionsBar(QVBoxLayout* mainLayout) {
    actionsGridLayout_ = new QGridLayout();
    actionsGridLayout_->setContentsMargins(0, 0, 0, 0);
    actionsGridLayout_->setHorizontalSpacing(8);
    actionsGridLayout_->setVerticalSpacing(6);
    actionsGridLayout_->setColumnStretch(1, 1);

    copyButtonsContainer_ = new QWidget(this);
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

    inspectAnalyzerBtn_ = new QPushButton(tr("Inspect in Frame Analyzer"), this);
    inspectAnalyzerBtn_->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    inspectAnalyzerBtn_->setMinimumHeight(28);

    actionsGridLayout_->addWidget(copyButtonsContainer_, 0, 0, 1, 1, Qt::AlignLeft | Qt::AlignVCenter);
    actionsGridLayout_->addWidget(inspectAnalyzerBtn_, 0, 2, 1, 1, Qt::AlignRight | Qt::AlignVCenter);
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
    connect(rebuildTimer_, &QTimer::timeout, this, &ModbusFrameBuilderWidget::rebuildFrame);

    connect(protocolCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &ModbusFrameBuilderWidget::onProtocolChanged);
    connect(functionCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &ModbusFrameBuilderWidget::onFunctionCodeChanged);
    connect(addressBaseCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &ModbusFrameBuilderWidget::onParameterChanged);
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
        paramGridLayout_->addWidget(protocolCombo_, 0, 1);
        paramGridLayout_->addWidget(slaveIdLabel_, 0, 2);
        paramGridLayout_->addWidget(slaveIdEdit_, 0, 3);
        paramGridLayout_->addWidget(functionLabel_, 1, 0);
        paramGridLayout_->addWidget(functionCombo_, 1, 1);
        paramGridLayout_->addWidget(addressBaseLabel_, 1, 2);
        paramGridLayout_->addWidget(addressBaseCombo_, 1, 3);
        paramGridLayout_->addWidget(addressLabel_, 2, 0);
        paramGridLayout_->addWidget(addressEdit_, 2, 1);
        paramGridLayout_->addWidget(quantityLabel_, 2, 2);
        paramGridLayout_->addWidget(quantitySpin_, 2, 3);
        paramGridLayout_->addWidget(writeDataLabel_, 3, 0);
        paramGridLayout_->addWidget(writeDataEdit_, 3, 1);
        paramGridLayout_->addWidget(dataFormatLabel_, 3, 2);
        paramGridLayout_->addWidget(dataFormatCombo_, 3, 3);
        paramGridLayout_->setColumnStretch(1, 1);
        paramGridLayout_->setColumnStretch(3, 1);
        paramGridLayout_->setColumnStretch(4, 1);
    } else {
        const QList<QPair<QWidget*, QWidget*>> rows{
            {protocolLabel_, protocolCombo_},
            {slaveIdLabel_, slaveIdEdit_},
            {functionLabel_, functionCombo_},
            {addressBaseLabel_, addressBaseCombo_},
            {addressLabel_, addressEdit_},
            {quantityLabel_, quantitySpin_},
            {writeDataLabel_, writeDataEdit_},
            {dataFormatLabel_, dataFormatCombo_},
        };
        for (int r = 0; r < rows.size(); ++r) {
            paramGridLayout_->addWidget(rows[r].first, r, 0);
            paramGridLayout_->addWidget(rows[r].second, r, 1);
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
        actionsGridLayout_->addWidget(copyButtonsContainer_, 0, 0, 1, 3, Qt::AlignLeft | Qt::AlignVCenter);
        actionsGridLayout_->addWidget(inspectAnalyzerBtn_, 1, 0, 1, 3, Qt::AlignLeft | Qt::AlignVCenter);
    } else {
        actionsGridLayout_->addWidget(copyButtonsContainer_, 0, 0, 1, 1, Qt::AlignLeft | Qt::AlignVCenter);
        actionsGridLayout_->addWidget(inspectAnalyzerBtn_, 0, 2, 1, 1, Qt::AlignRight | Qt::AlignVCenter);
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
        const int copyNeeded = (copySpacedBtn_ ? copySpacedBtn_->sizeHint().width() : 0)
            + (copyCompactBtn_ ? copyCompactBtn_->sizeHint().width() : 0)
            + (copyCArrayBtn_ ? copyCArrayBtn_->sizeHint().width() : 0) + 12;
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
        const QColor errColor = common::theme_ui::errorTextColor(pal);
        const bool dark = common::theme_ui::isDarkPalette(pal);
        const QString bgHex = dark ? QStringLiteral("#3b1c20") : QStringLiteral("#ffebee");
        const QString borderHex = dark ? QStringLiteral("#8c3740") : QStringLiteral("#ef9a9a");
        errorLabel_->setStyleSheet(
            QStringLiteral("QLabel { color: %1; background-color: %2; border: 1px solid %3; "
                           "border-radius: 4px; font-weight: bold; padding: 4px 8px; }")
                .arg(errColor.name(QColor::HexRgb), bgHex, borderHex));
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
    if (addressEdit_) addressEdit_->setPlaceholderText(tr("e.g. 0, 0x0000, 40001"));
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
    if (inspectAnalyzerBtn_) inspectAnalyzerBtn_->setText(tr("Inspect in Frame Analyzer"));

    if (breakdownTable_) {
        breakdownTable_->setHorizontalHeaderLabels({tr("Field"), tr("Hex"), tr("Description")});
    }

    if (addressBaseCombo_) {
        const QSignalBlocker blocker(addressBaseCombo_);
        addressBaseCombo_->setItemText(0, tr("0-Based (PDU: 0-65535)"));
        addressBaseCombo_->setItemText(1, tr("1-Based (PLC: 1-65536)"));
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
            const auto fc = static_cast<modbus::base::FunctionCode>(functionCombo_->itemData(i).toInt());
            functionCombo_->setItemText(i, formatFunctionCodeName(fc));
        }
    }

    updateFormVisibility();
    updateAdaptiveLayout();
    // Do not cancel an already scheduled parameter rebuild when a queued
    // LanguageChange arrives in the same event-loop turn.
    if (!rebuildTimer_->isActive()) rebuildFrame();
}

void ModbusFrameBuilderWidget::onProtocolChanged(int /*index*/) {
    updateFormVisibility();
    onParameterChanged();
}

void ModbusFrameBuilderWidget::onFunctionCodeChanged(int /*index*/) {
    updateFormVisibility();
    onParameterChanged();
}

void ModbusFrameBuilderWidget::onParameterChanged() {
    if (isSyncing_) return;
    saveSettings();
    // Invalidate immediately: copying must never expose the previous frame
    // while a coalesced rebuild is pending.
    currentAdu_.clear();
    currentSpacedHex_.clear();
    hexOutputEdit_->clear();
    breakdownTable_->setRowCount(0);
    copySpacedBtn_->setEnabled(false);
    copyCompactBtn_->setEnabled(false);
    copyCArrayBtn_->setEnabled(false);
    inspectAnalyzerBtn_->setEnabled(false);
    rebuildTimer_->start();
}

void ModbusFrameBuilderWidget::updateFormVisibility() {
    const int proto = protocolCombo_ ? protocolCombo_->currentIndex() : 0;
    const bool isTcp = (proto == 1);

    if (slaveIdLabel_) {
        slaveIdLabel_->setText(isTcp ? tr("Unit ID:") : tr("Slave ID:"));
    }
    if (slaveIdEdit_) {
        slaveIdEdit_->setPlaceholderText(isTcp ? tr("1 - 255") : tr("1 - 247"));
    }

    const auto fc = functionCombo_
                        ? static_cast<modbus::base::FunctionCode>(functionCombo_->currentData().toInt())
                        : modbus::base::FunctionCode::ReadHoldingRegisters;

    const bool isRead = (fc == modbus::base::FunctionCode::ReadCoils ||
                         fc == modbus::base::FunctionCode::ReadDiscreteInputs ||
                         fc == modbus::base::FunctionCode::ReadHoldingRegisters ||
                         fc == modbus::base::FunctionCode::ReadInputRegisters);

    const bool isSingleWrite = (fc == modbus::base::FunctionCode::WriteSingleCoil ||
                                fc == modbus::base::FunctionCode::WriteSingleRegister);

    const bool isMultiWrite = (fc == modbus::base::FunctionCode::WriteMultipleCoils ||
                               fc == modbus::base::FunctionCode::WriteMultipleRegisters);

    // Quantity visibility and ranges
    if (quantityLabel_) quantityLabel_->setVisible(isRead || isMultiWrite);
    if (quantitySpin_) {
        quantitySpin_->setVisible(isRead || isMultiWrite);
        const QSignalBlocker blocker(quantitySpin_);
        if (fc == modbus::base::FunctionCode::ReadCoils || fc == modbus::base::FunctionCode::ReadDiscreteInputs) {
            quantitySpin_->setRange(1, 2000);
        } else if (fc == modbus::base::FunctionCode::ReadHoldingRegisters || fc == modbus::base::FunctionCode::ReadInputRegisters) {
            quantitySpin_->setRange(1, 125);
        } else if (fc == modbus::base::FunctionCode::WriteMultipleCoils) {
            quantitySpin_->setRange(1, 1968);
        } else if (fc == modbus::base::FunctionCode::WriteMultipleRegisters) {
            quantitySpin_->setRange(1, 123);
        }
    }

    // Write data controls visibility
    const bool showWrite = (isSingleWrite || isMultiWrite);
    if (writeDataLabel_) writeDataLabel_->setVisible(showWrite);
    if (writeDataEdit_) {
        writeDataEdit_->setVisible(showWrite);
        if (fc == modbus::base::FunctionCode::WriteSingleCoil) {
            writeDataEdit_->setPlaceholderText(tr("e.g. ON, OFF, 1, 0, or FF00"));
        } else if (fc == modbus::base::FunctionCode::WriteSingleRegister) {
            writeDataEdit_->setPlaceholderText(tr("e.g. 1234 or 0x1234"));
        } else if (fc == modbus::base::FunctionCode::WriteMultipleCoils) {
            writeDataEdit_->setPlaceholderText(tr("e.g. 1 0 1 1 (matching quantity)"));
        } else if (fc == modbus::base::FunctionCode::WriteMultipleRegisters) {
            writeDataEdit_->setPlaceholderText(tr("e.g. 0001 0002 or 1, 2"));
        }
    }
    if (dataFormatLabel_) dataFormatLabel_->setVisible(showWrite);
    if (dataFormatCombo_) dataFormatCombo_->setVisible(showWrite);
}

void ModbusFrameBuilderWidget::clearBuilderOutput(const QString& errorMsg) {
    errorLabel_->setText(errorMsg);
    errorLabel_->setVisible(true);
    hexOutputEdit_->clear();
    breakdownTable_->setRowCount(0);
    copySpacedBtn_->setEnabled(false);
    copyCompactBtn_->setEnabled(false);
    copyCArrayBtn_->setEnabled(false);
    inspectAnalyzerBtn_->setEnabled(false);
    currentAdu_.clear();
    currentSpacedHex_.clear();
}

void ModbusFrameBuilderWidget::commitBuiltFrame(int proto, uint8_t slaveOrUnitId,
                                                ::modbus::base::FunctionCode fc,
                                                uint16_t startPduAddr,
                                                const ::modbus::base::Pdu& pdu) {
    currentAdu_ = (proto == 0) ? modbus::base::buildRtuAdu(slaveOrUnitId, pdu)
                : (proto == 1) ? modbus::base::buildTcpAdu(slaveOrUnitId, pdu, 0x0000)
                               : modbus::base::buildAsciiAdu(slaveOrUnitId, pdu);
    currentSpacedHex_ = (proto == 2) ? QString::fromLatin1(currentAdu_).trimmed()
                                     : QString::fromLatin1(currentAdu_.toHex(' ')).toUpper();
    hexOutputEdit_->setText(currentSpacedHex_);
    errorLabel_->setVisible(false);
    copySpacedBtn_->setEnabled(true);
    copyCompactBtn_->setEnabled(true);
    copyCArrayBtn_->setEnabled(true);
    inspectAnalyzerBtn_->setEnabled(true);
    populateFieldTable(proto, slaveOrUnitId, fc, startPduAddr, quantitySpin_->value(), currentAdu_);
}

void ModbusFrameBuilderWidget::rebuildFrame() {
    if (!protocolCombo_ || !functionCombo_ || !slaveIdEdit_ || !addressEdit_ || !quantitySpin_) return;
    rebuildTimer_->stop();

    const int proto = protocolCombo_->currentIndex();
    const bool isTcp = (proto == 1);
    const auto fc = static_cast<modbus::base::FunctionCode>(functionCombo_->currentData().toInt());

    bool idOk = false;
    const int parsedId = ui::common::data_helper::parseSmartInt(slaveIdEdit_->text().trimmed(), &idOk);
    const int maxId = isTcp ? 255 : 247;
    if (!idOk || parsedId < 1 || parsedId > maxId) {
        clearBuilderOutput(tr("Invalid %1 (%2). Valid range: 1 - %3.")
            .arg(isTcp ? tr("Unit ID") : tr("Slave ID")).arg(slaveIdEdit_->text().trimmed()).arg(maxId));
        return;
    }

    const auto base = static_cast<modbus::address::AddressBase>(addressBaseCombo_->currentData().toInt());
    const auto addrResult = modbus::address::toPduAddress(addressEdit_->text().trimmed(), base);
    if (!addrResult.isValid) {
        clearBuilderOutput(addrResult.errorMessage.isEmpty()
            ? tr("Invalid start address: %1").arg(addressEdit_->text().trimmed()) : addrResult.errorMessage);
        return;
    }

    const int quantity = quantitySpin_->value();
    const bool isRead = (fc == modbus::base::FunctionCode::ReadCoils ||
                         fc == modbus::base::FunctionCode::ReadDiscreteInputs ||
                         fc == modbus::base::FunctionCode::ReadHoldingRegisters ||
                         fc == modbus::base::FunctionCode::ReadInputRegisters);

    QString errorMsg;
    std::optional<modbus::base::Pdu> pduOpt = isRead
        ? modbus::base::pdu_builder::buildReadRequest(fc, addrResult.pduAddress, quantity, &errorMsg)
        : std::nullopt;
    if (!isRead) {
        if (const auto raw = resolveWritePayload(fc, quantity, writeDataEdit_->text().trimmed(), dataFormatCombo_->currentIndex(), &errorMsg)) {
            pduOpt = modbus::base::pdu_builder::buildWriteRequest(fc, addrResult.pduAddress, quantity, *raw, &errorMsg);
        }
    }
    if (!pduOpt || !errorMsg.isEmpty()) {
        clearBuilderOutput(errorMsg.isEmpty() ? tr("Failed to build Modbus PDU.") : errorMsg);
        return;
    }
    const bool isSingleWrite = (fc == modbus::base::FunctionCode::WriteSingleCoil || fc == modbus::base::FunctionCode::WriteSingleRegister);
    if (static_cast<int>(addrResult.pduAddress) + (isSingleWrite ? 1 : quantity) > 65536) {
        clearBuilderOutput(tr("Address range exceeds 65535."));
        return;
    }
    commitBuiltFrame(proto, static_cast<uint8_t>(parsedId), fc, addrResult.pduAddress, *pduOpt);
}

void ModbusFrameBuilderWidget::populateFieldTable(int protocol, uint8_t slaveOrUnitId,
                                                 ::modbus::base::FunctionCode fc,
                                                 uint16_t startPduAddr, int quantity,
                                                 const QByteArray& adu) {
    breakdownTable_->setRowCount(0);
    const bool isCoil = (fc == modbus::base::FunctionCode::ReadCoils ||
                         fc == modbus::base::FunctionCode::ReadDiscreteInputs ||
                         fc == modbus::base::FunctionCode::WriteSingleCoil ||
                         fc == modbus::base::FunctionCode::WriteMultipleCoils);

    if (protocol == 0) {
        // MODBUS RTU
        // Slave ID (1 byte)
        addBreakdownRow(breakdownTable_, tr("Slave ID"),
                        QString::fromLatin1(adu.mid(0, 1).toHex()).toUpper(),
                        tr("Device address %1 (0x%2)").arg(slaveOrUnitId).arg(slaveOrUnitId, 2, 16, QLatin1Char('0')).toUpper());

        // Function Code (1 byte)
        addBreakdownRow(breakdownTable_, tr("Function Code"),
                        QString::fromLatin1(adu.mid(1, 1).toHex()).toUpper(),
                        formatFunctionCodeName(fc));

        // PDU Payload
        if (fc == modbus::base::FunctionCode::ReadCoils ||
            fc == modbus::base::FunctionCode::ReadDiscreteInputs ||
            fc == modbus::base::FunctionCode::ReadHoldingRegisters ||
            fc == modbus::base::FunctionCode::ReadInputRegisters) {
            addBreakdownRow(breakdownTable_, tr("Start Address"),
                            QString::fromLatin1(adu.mid(2, 2).toHex(' ')).toUpper(),
                            tr("Address %1 (0x%2)").arg(startPduAddr).arg(startPduAddr, 4, 16, QLatin1Char('0')).toUpper());
            addBreakdownRow(breakdownTable_, tr("Quantity"),
                            QString::fromLatin1(adu.mid(4, 2).toHex(' ')).toUpper(),
                            tr("%1 %2 (0x%3)").arg(quantity).arg(isCoil ? tr("coils") : tr("registers")).arg(quantity, 4, 16, QLatin1Char('0')).toUpper());
        } else if (fc == modbus::base::FunctionCode::WriteSingleCoil) {
            addBreakdownRow(breakdownTable_, tr("Coil Address"),
                            QString::fromLatin1(adu.mid(2, 2).toHex(' ')).toUpper(),
                            tr("Address %1 (0x%2)").arg(startPduAddr).arg(startPduAddr, 4, 16, QLatin1Char('0')).toUpper());
            const bool on = (adu.mid(4, 2) == QByteArray::fromHex("FF00"));
            addBreakdownRow(breakdownTable_, tr("Output Value"),
                            QString::fromLatin1(adu.mid(4, 2).toHex(' ')).toUpper(),
                            on ? tr("Coil ON (0xFF00)") : tr("Coil OFF (0x0000)"));
        } else if (fc == modbus::base::FunctionCode::WriteSingleRegister) {
            addBreakdownRow(breakdownTable_, tr("Register Address"),
                            QString::fromLatin1(adu.mid(2, 2).toHex(' ')).toUpper(),
                            tr("Address %1 (0x%2)").arg(startPduAddr).arg(startPduAddr, 4, 16, QLatin1Char('0')).toUpper());
            const uint16_t regVal = (static_cast<uint8_t>(adu[4]) << 8) | static_cast<uint8_t>(adu[5]);
            addBreakdownRow(breakdownTable_, tr("Register Value"),
                            QString::fromLatin1(adu.mid(4, 2).toHex(' ')).toUpper(),
                            tr("Value: %1 (0x%2)").arg(regVal).arg(regVal, 4, 16, QLatin1Char('0')).toUpper());
        } else if (fc == modbus::base::FunctionCode::WriteMultipleCoils ||
                   fc == modbus::base::FunctionCode::WriteMultipleRegisters) {
            addBreakdownRow(breakdownTable_, tr("Start Address"),
                            QString::fromLatin1(adu.mid(2, 2).toHex(' ')).toUpper(),
                            tr("Address %1 (0x%2)").arg(startPduAddr).arg(startPduAddr, 4, 16, QLatin1Char('0')).toUpper());
            addBreakdownRow(breakdownTable_, tr("Quantity"),
                            QString::fromLatin1(adu.mid(4, 2).toHex(' ')).toUpper(),
                            tr("%1 %2").arg(quantity).arg(isCoil ? tr("coils") : tr("registers")));
            addBreakdownRow(breakdownTable_, tr("Byte Count"),
                            QString::fromLatin1(adu.mid(6, 1).toHex()).toUpper(),
                            tr("%1 bytes").arg(static_cast<uint8_t>(adu[6])));
            const int dataLen = qMax(0, adu.size() - 7 - 2);
            addBreakdownRow(breakdownTable_, tr("Write Payload"),
                            QString::fromLatin1(adu.mid(7, dataLen).toHex(' ')).toUpper(),
                            tr("Packed output data (%1 bytes)").arg(dataLen));
        }

        // CRC-16 (2 bytes, LE)
        addBreakdownRow(breakdownTable_, tr("CRC-16"),
                        QString::fromLatin1(adu.right(2).toHex(' ')).toUpper(),
                        tr("CRC-16/MODBUS (LE: Low byte first)"));

    } else if (protocol == 1) {
        // MODBUS TCP
        // MBAP Header (7 bytes)
        addBreakdownRow(breakdownTable_, tr("Transaction ID"),
                        QString::fromLatin1(adu.mid(0, 2).toHex(' ')).toUpper(),
                        tr("Transaction Identifier (0x0000)"));
        addBreakdownRow(breakdownTable_, tr("Protocol ID"),
                        QString::fromLatin1(adu.mid(2, 2).toHex(' ')).toUpper(),
                        tr("0x0000 = Modbus Protocol"));
        const uint16_t len = (static_cast<uint8_t>(adu[4]) << 8) | static_cast<uint8_t>(adu[5]);
        addBreakdownRow(breakdownTable_, tr("Length"),
                        QString::fromLatin1(adu.mid(4, 2).toHex(' ')).toUpper(),
                        tr("%1 bytes following").arg(len));
        addBreakdownRow(breakdownTable_, tr("Unit ID"),
                        QString::fromLatin1(adu.mid(6, 1).toHex()).toUpper(),
                        tr("Unit identifier %1 (0x%2)").arg(slaveOrUnitId).arg(slaveOrUnitId, 2, 16, QLatin1Char('0')).toUpper());

        // Function Code (1 byte)
        addBreakdownRow(breakdownTable_, tr("Function Code"),
                        QString::fromLatin1(adu.mid(7, 1).toHex()).toUpper(),
                        formatFunctionCodeName(fc));

        // PDU Payload (starting from index 8)
        if (fc == modbus::base::FunctionCode::ReadCoils ||
            fc == modbus::base::FunctionCode::ReadDiscreteInputs ||
            fc == modbus::base::FunctionCode::ReadHoldingRegisters ||
            fc == modbus::base::FunctionCode::ReadInputRegisters) {
            addBreakdownRow(breakdownTable_, tr("Start Address"),
                            QString::fromLatin1(adu.mid(8, 2).toHex(' ')).toUpper(),
                            tr("Address %1 (0x%2)").arg(startPduAddr).arg(startPduAddr, 4, 16, QLatin1Char('0')).toUpper());
            addBreakdownRow(breakdownTable_, tr("Quantity"),
                            QString::fromLatin1(adu.mid(10, 2).toHex(' ')).toUpper(),
                            tr("%1 %2 (0x%3)").arg(quantity).arg(isCoil ? tr("coils") : tr("registers")).arg(quantity, 4, 16, QLatin1Char('0')).toUpper());
        } else if (fc == modbus::base::FunctionCode::WriteSingleCoil) {
            addBreakdownRow(breakdownTable_, tr("Coil Address"),
                            QString::fromLatin1(adu.mid(8, 2).toHex(' ')).toUpper(),
                            tr("Address %1 (0x%2)").arg(startPduAddr).arg(startPduAddr, 4, 16, QLatin1Char('0')).toUpper());
            const bool on = (adu.mid(10, 2) == QByteArray::fromHex("FF00"));
            addBreakdownRow(breakdownTable_, tr("Output Value"),
                            QString::fromLatin1(adu.mid(10, 2).toHex(' ')).toUpper(),
                            on ? tr("Coil ON (0xFF00)") : tr("Coil OFF (0x0000)"));
        } else if (fc == modbus::base::FunctionCode::WriteSingleRegister) {
            addBreakdownRow(breakdownTable_, tr("Register Address"),
                            QString::fromLatin1(adu.mid(8, 2).toHex(' ')).toUpper(),
                            tr("Address %1 (0x%2)").arg(startPduAddr).arg(startPduAddr, 4, 16, QLatin1Char('0')).toUpper());
            const uint16_t regVal = (static_cast<uint8_t>(adu[10]) << 8) | static_cast<uint8_t>(adu[11]);
            addBreakdownRow(breakdownTable_, tr("Register Value"),
                            QString::fromLatin1(adu.mid(10, 2).toHex(' ')).toUpper(),
                            tr("Value: %1 (0x%2)").arg(regVal).arg(regVal, 4, 16, QLatin1Char('0')).toUpper());
        } else if (fc == modbus::base::FunctionCode::WriteMultipleCoils ||
                   fc == modbus::base::FunctionCode::WriteMultipleRegisters) {
            addBreakdownRow(breakdownTable_, tr("Start Address"),
                            QString::fromLatin1(adu.mid(8, 2).toHex(' ')).toUpper(),
                            tr("Address %1 (0x%2)").arg(startPduAddr).arg(startPduAddr, 4, 16, QLatin1Char('0')).toUpper());
            addBreakdownRow(breakdownTable_, tr("Quantity"),
                            QString::fromLatin1(adu.mid(10, 2).toHex(' ')).toUpper(),
                            tr("%1 %2").arg(quantity).arg(isCoil ? tr("coils") : tr("registers")));
            addBreakdownRow(breakdownTable_, tr("Byte Count"),
                            QString::fromLatin1(adu.mid(12, 1).toHex()).toUpper(),
                            tr("%1 bytes").arg(static_cast<uint8_t>(adu[12])));
            const int dataLen = qMax(0, adu.size() - 13);
            addBreakdownRow(breakdownTable_, tr("Write Payload"),
                            QString::fromLatin1(adu.mid(13, dataLen).toHex(' ')).toUpper(),
                            tr("Packed output data (%1 bytes)").arg(dataLen));
        }

    } else {
        // MODBUS ASCII
        addBreakdownRow(breakdownTable_, tr("Start Delimiter"),
                        QStringLiteral("3A (':')"),
                        tr("ASCII Colon delimiter"));

        addBreakdownRow(breakdownTable_, tr("Slave ID"),
                        QString::fromLatin1(adu.mid(1, 2)),
                        tr("Device address %1 (0x%2)").arg(slaveOrUnitId).arg(slaveOrUnitId, 2, 16, QLatin1Char('0')).toUpper());

        addBreakdownRow(breakdownTable_, tr("Function Code"),
                        QString::fromLatin1(adu.mid(3, 2)),
                        formatFunctionCodeName(fc));

        if (fc == modbus::base::FunctionCode::ReadCoils ||
            fc == modbus::base::FunctionCode::ReadDiscreteInputs ||
            fc == modbus::base::FunctionCode::ReadHoldingRegisters ||
            fc == modbus::base::FunctionCode::ReadInputRegisters) {
            addBreakdownRow(breakdownTable_, tr("Start Address"),
                            QString::fromLatin1(adu.mid(5, 4)),
                            tr("Address %1 (0x%2)").arg(startPduAddr).arg(startPduAddr, 4, 16, QLatin1Char('0')).toUpper());
            addBreakdownRow(breakdownTable_, tr("Quantity"),
                            QString::fromLatin1(adu.mid(9, 4)),
                            tr("%1 %2").arg(quantity).arg(isCoil ? tr("coils") : tr("registers")));
        } else {
            const int payloadLen = qMax(0, adu.size() - 5 - 4); // minus start(1)+slave(2)+fc(2) and lrc(2)+crlf(2)
            addBreakdownRow(breakdownTable_, tr("PDU Payload"),
                            QString::fromLatin1(adu.mid(5, payloadLen)),
                            tr("ASCII encoded PDU data"));
        }

        addBreakdownRow(breakdownTable_, tr("LRC Checksum"),
                        QString::fromLatin1(adu.mid(adu.size() - 4, 2)),
                        tr("Longitudinal Redundancy Check"));

        addBreakdownRow(breakdownTable_, tr("End Delimiter"),
                        QStringLiteral("0D 0A (\"\\r\\n\")"),
                        tr("Carriage Return & Line Feed"));
    }
}

void ModbusFrameBuilderWidget::onCopySpacedHexClicked() {
    if (currentAdu_.isEmpty()) return;
    const int proto = protocolCombo_ ? protocolCombo_->currentIndex() : 0;
    const QString text = (proto == 2)
                             ? QString::fromLatin1(currentAdu_.toHex(' ')).toUpper()
                             : currentSpacedHex_;
    copyToClipboard(text, tr("Spaced Hex copied to clipboard"));
}

void ModbusFrameBuilderWidget::onCopyCompactHexClicked() {
    if (currentAdu_.isEmpty()) return;
    const int proto = protocolCombo_ ? protocolCombo_->currentIndex() : 0;
    const QString text = (proto == 2)
                             ? QString::fromLatin1(currentAdu_).trimmed()
                             : QString::fromLatin1(currentAdu_.toHex()).toUpper();
    copyToClipboard(text, tr("Compact Hex copied to clipboard"));
}

void ModbusFrameBuilderWidget::onCopyCArrayClicked() {
    if (currentAdu_.isEmpty()) return;
    const int proto = protocolCombo_ ? protocolCombo_->currentIndex() : 0;
    QString cCode;
    if (proto == 2) {
        cCode = QString("const char frame[] = \"%1\\r\\n\";")
                    .arg(QString::fromLatin1(currentAdu_).trimmed());
    } else {
        QStringList hexBytes;
        hexBytes.reserve(currentAdu_.size());
        for (int i = 0; i < currentAdu_.size(); ++i) {
            hexBytes.append(QStringLiteral("0x%1")
                                .arg(QString::number(static_cast<uint8_t>(currentAdu_.at(i)), 16)
                                         .rightJustified(2, QLatin1Char('0'))
                                         .toUpper()));
        }
        cCode = QString("const uint8_t frame[%1] = { %2 };")
                    .arg(currentAdu_.size())
                    .arg(hexBytes.join(QStringLiteral(", ")));
    }
    copyToClipboard(cCode, tr("C array declaration copied to clipboard"));
}

void ModbusFrameBuilderWidget::onInspectInAnalyzerClicked() {
    if (currentAdu_.isEmpty()) return;
    emit inspectInAnalyzerRequested(currentSpacedHex_);
}

void ModbusFrameBuilderWidget::copyToClipboard(const QString& text, const QString& message) {
    if (auto* cb = QGuiApplication::clipboard()) {
        cb->setText(text);
    }
    emit frameCopied(text);
    if (isVisible()) {
        QToolTip::showText(QCursor::pos(), message, this, {}, 1500);
    }
}

void ModbusFrameBuilderWidget::loadSettings() {
    if (!settingsService_) return;
    isSyncing_ = true;

    auto getSetting = [this](const char* keyPtr, const QVariant& def) -> QVariant {
        const QString key = QString::fromLatin1(keyPtr);
        if (!settingsService_->contains(key)) return def;
        const QVariant v = settingsService_->value(key);
        return v.isValid() ? v : def;
    };

    const int proto = getSetting(core::common::settings_keys::kModbusBuilderProtocol, 0).toInt();
    if (proto >= 0 && proto < protocolCombo_->count()) {
        protocolCombo_->setCurrentIndex(proto);
    }

    slaveIdEdit_->setText(
        getSetting(core::common::settings_keys::kModbusBuilderSlaveId, QStringLiteral("1")).toString());

    const int fcIdx = getSetting(core::common::settings_keys::kModbusBuilderFunctionCode, 2).toInt();
    if (fcIdx >= 0 && fcIdx < functionCombo_->count()) {
        functionCombo_->setCurrentIndex(fcIdx);
    }

    const int baseIdx = getSetting(core::common::settings_keys::kModbusBuilderAddressBase, 0).toInt();
    if (baseIdx >= 0 && baseIdx < addressBaseCombo_->count()) {
        addressBaseCombo_->setCurrentIndex(baseIdx);
    }

    addressEdit_->setText(
        getSetting(core::common::settings_keys::kModbusBuilderStartAddress, QStringLiteral("0x0000")).toString());

    quantitySpin_->setValue(
        getSetting(core::common::settings_keys::kModbusBuilderQuantity, 2).toInt());

    writeDataEdit_->setText(
        getSetting(core::common::settings_keys::kModbusBuilderWriteData, QStringLiteral("0001 0002")).toString());

    const int fmtIdx = getSetting(core::common::settings_keys::kModbusBuilderDataFormat, 0).toInt();
    if (fmtIdx >= 0 && fmtIdx < dataFormatCombo_->count()) {
        dataFormatCombo_->setCurrentIndex(fmtIdx);
    }

    isSyncing_ = false;
}

void ModbusFrameBuilderWidget::saveSettings() {
    if (!settingsService_ || isSyncing_) return;

    settingsService_->setValue(QString::fromLatin1(core::common::settings_keys::kModbusBuilderProtocol),
                               protocolCombo_->currentIndex());
    settingsService_->setValue(QString::fromLatin1(core::common::settings_keys::kModbusBuilderSlaveId),
                               slaveIdEdit_->text());
    settingsService_->setValue(QString::fromLatin1(core::common::settings_keys::kModbusBuilderFunctionCode),
                               functionCombo_->currentIndex());
    settingsService_->setValue(QString::fromLatin1(core::common::settings_keys::kModbusBuilderAddressBase),
                               addressBaseCombo_->currentIndex());
    settingsService_->setValue(QString::fromLatin1(core::common::settings_keys::kModbusBuilderStartAddress),
                               addressEdit_->text());
    settingsService_->setValue(QString::fromLatin1(core::common::settings_keys::kModbusBuilderQuantity),
                               quantitySpin_->value());
    settingsService_->setValue(QString::fromLatin1(core::common::settings_keys::kModbusBuilderWriteData),
                               writeDataEdit_->text());
    settingsService_->setValue(QString::fromLatin1(core::common::settings_keys::kModbusBuilderDataFormat),
                               dataFormatCombo_->currentIndex());
}

} // namespace ui::views::converter
