// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "views/converter/Ieee754ConverterWidget.h"
#include "common/FlowLayout.h"
#include "common/ThemeUi.h"
#include "modbus/base/RegisterValueDecoder.h"
#include "modbus/base/ModbusByteOrder.h"

#include <QButtonGroup>
#include <QClipboard>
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
#include <QRadioButton>
#include <QResizeEvent>
#include <QScrollBar>
#include <QTableWidget>
#include <QToolTip>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace ui::views::converter {

namespace {

constexpr int kInputTwoColEnterWidth = 620;
constexpr int kInputWrapHysteresisPx = 24;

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

QString badgeStyleSheet(const QColor& accent, bool isDark) {
    const int bgAlpha = isDark ? 42 : 28;
    return QStringLiteral(
               "QLabel { padding: 3px 8px; border-radius: 4px; "
               "background-color: rgba(%1, %2, %3, %4); border: 1px solid %5; }")
        .arg(accent.red())
        .arg(accent.green())
        .arg(accent.blue())
        .arg(bgAlpha)
        .arg(accent.name(QColor::HexRgb));
}

// Helper to format float with high precision
QString formatDouble(double val, int sigDigits = 9) {
    if (std::isnan(val)) {
        return QStringLiteral("NaN");
    }
    if (std::isinf(val)) {
        return std::signbit(val) ? QStringLiteral("-Infinity") : QStringLiteral("+Infinity");
    }
    return modbus::codec::formatFloatScientific(val, sigDigits);
}

bool tryParseFloatText(const QString& text, bool isFloat32, uint64_t* rawOut) {
    bool ok = false;
    if (isFloat32) {
        float val = 0.0f;
        if (text.compare(QStringLiteral("nan"), Qt::CaseInsensitive) == 0) {
            val = std::numeric_limits<float>::quiet_NaN();
            ok = true;
        } else if (text.compare(QStringLiteral("+inf"), Qt::CaseInsensitive) == 0 ||
                   text.compare(QStringLiteral("inf"), Qt::CaseInsensitive) == 0) {
            val = std::numeric_limits<float>::infinity();
            ok = true;
        } else if (text.compare(QStringLiteral("-inf"), Qt::CaseInsensitive) == 0) {
            val = -std::numeric_limits<float>::infinity();
            ok = true;
        } else {
            val = text.toFloat(&ok);
        }
        if (ok && rawOut) {
            uint32_t u32 = 0;
            std::memcpy(&u32, &val, 4);
            *rawOut = u32;
        }
        return ok;
    }

    double val = 0.0;
    if (text.compare(QStringLiteral("nan"), Qt::CaseInsensitive) == 0) {
        val = std::numeric_limits<double>::quiet_NaN();
        ok = true;
    } else if (text.compare(QStringLiteral("+inf"), Qt::CaseInsensitive) == 0 ||
               text.compare(QStringLiteral("inf"), Qt::CaseInsensitive) == 0) {
        val = std::numeric_limits<double>::infinity();
        ok = true;
    } else if (text.compare(QStringLiteral("-inf"), Qt::CaseInsensitive) == 0) {
        val = -std::numeric_limits<double>::infinity();
        ok = true;
    } else {
        val = text.toDouble(&ok);
    }
    if (ok && rawOut) {
        uint64_t u64 = 0;
        std::memcpy(&u64, &val, 8);
        *rawOut = u64;
    }
    return ok;
}

} // namespace

Ieee754ConverterWidget::Ieee754ConverterWidget(QWidget* parent)
    : QWidget(parent)
{
    setupUi();
    applyThemeStyles();
    updateAllViewsFromRaw();
}

void Ieee754ConverterWidget::setupUi()
{
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(12, 10, 12, 12);
    mainLayout->setSpacing(10);

    setupPrecisionSection(mainLayout);
    setupPresetsSection(mainLayout);
    mainLayout->addWidget(createSectionDivider(this));
    setupInputSection(mainLayout);
    mainLayout->addWidget(createSectionDivider(this));
    setupMatrixSection(mainLayout);
    mainLayout->addWidget(createSectionDivider(this));
    setupBitfieldSection(mainLayout);
    mainLayout->addStretch(1);

    retranslateUi();
    updateAdaptiveLayout();
}

void Ieee754ConverterWidget::setupPrecisionSection(QVBoxLayout* mainLayout)
{
    precisionTitleLabel_ = createSectionHeader(tr("Precision"), this);
    mainLayout->addWidget(precisionTitleLabel_);

    auto* precisionRow = new common::FlowLayout(0, 12, 6);
    radioFloat32_ = new QRadioButton(tr("Float32 (32-bit, 2 Regs)"), this);
    radioFloat64_ = new QRadioButton(tr("Float64 (64-bit, 4 Regs)"), this);
    radioFloat32_->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    radioFloat64_->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    radioFloat32_->setChecked(true);

    precisionBtnGroup_ = new QButtonGroup(this);
    precisionBtnGroup_->addButton(radioFloat32_, 0);
    precisionBtnGroup_->addButton(radioFloat64_, 1);
    precisionRow->addWidget(radioFloat32_);
    precisionRow->addWidget(radioFloat64_);

    connect(precisionBtnGroup_, &QButtonGroup::idClicked, this, &Ieee754ConverterWidget::onPrecisionChanged);
    mainLayout->addLayout(precisionRow);
}

void Ieee754ConverterWidget::setupPresetsSection(QVBoxLayout* mainLayout)
{
    presetsTitleLabel_ = createSectionHeader(tr("Quick Presets"), this);
    mainLayout->addWidget(presetsTitleLabel_);

    presetsContainer_ = new QWidget(this);
    presetsContainer_->setObjectName(QStringLiteral("ieeePresetsContainer"));
    auto* presetsFlow = new common::FlowLayout(presetsContainer_, 0, 6, 6);

    auto addPreset = [this, presetsFlow](const QString& label, double val) -> QPushButton* {
        auto* btn = new QPushButton(label, presetsContainer_);
        btn->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
        btn->setMinimumHeight(26);
        connect(btn, &QPushButton::clicked, this, [this, val]() { onPresetClicked(val); });
        presetsFlow->addWidget(btn);
        presetButtons_.append(btn);
        return btn;
    };

    addPreset(QStringLiteral("0.0"), 0.0);
    addPreset(QStringLiteral("1.0"), 1.0);
    addPreset(QStringLiteral("-1.0"), -1.0);
    addPreset(QStringLiteral("100.0"), 100.0);
    addPreset(QStringLiteral("123.456"), 123.456);
    addPreset(QStringLiteral("π"), 3.141592653589793);

    maxNormalBtn_ = new QPushButton(tr("Max Normal"), presetsContainer_);
    maxNormalBtn_->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    maxNormalBtn_->setMinimumHeight(26);
    connect(maxNormalBtn_, &QPushButton::clicked, this, [this]() {
        const double maxNormal = (precision_ == Precision::Float32)
            ? static_cast<double>(std::numeric_limits<float>::max())
            : std::numeric_limits<double>::max();
        onPresetClicked(maxNormal);
    });
    presetsFlow->addWidget(maxNormalBtn_);
    presetButtons_.append(maxNormalBtn_);

    infBtn_ = addPreset(tr("+Infinity"), std::numeric_limits<double>::infinity());
    nanBtn_ = addPreset(tr("NaN"), std::numeric_limits<double>::quiet_NaN());
    mainLayout->addWidget(presetsContainer_);
}

void Ieee754ConverterWidget::setupInputSection(QVBoxLayout* mainLayout)
{
    inputTitleLabel_ = createSectionHeader(tr("Interactive Inputs (Two-Way Live Sync)"), this);
    mainLayout->addWidget(inputTitleLabel_);

    inputGridLayout_ = new QGridLayout();
    inputGridLayout_->setContentsMargins(0, 0, 0, 0);
    inputGridLayout_->setHorizontalSpacing(10);
    inputGridLayout_->setVerticalSpacing(6);

    auto configureEdit = [this](const QString& placeholder) -> QLineEdit* {
        auto* edit = new QLineEdit(this);
        edit->setPlaceholderText(placeholder);
        edit->setMinimumWidth(140);
        edit->setMaximumWidth(420);
        edit->setMinimumHeight(28);
        edit->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        return edit;
    };

    floatLabel_ = new QLabel(tr("Floating Point:"), this);
    floatEdit_ = configureEdit(tr("e.g. 123.456, -1.0, 1e-5, NaN, Inf"));
    hexLabel_ = new QLabel(tr("Hex (Big-Endian):"), this);
    hexEdit_ = configureEdit(tr("e.g. 42 F6 E9 79 or 42F6E979"));
    signedLabel_ = new QLabel(tr("Signed Integer:"), this);
    signedEdit_ = configureEdit({});
    unsignedLabel_ = new QLabel(tr("Unsigned Integer:"), this);
    unsignedEdit_ = configureEdit({});

    connect(floatEdit_, &QLineEdit::textEdited, this, &Ieee754ConverterWidget::onFloatInputEdited);
    connect(hexEdit_, &QLineEdit::textEdited, this, &Ieee754ConverterWidget::onHexInputEdited);
    connect(signedEdit_, &QLineEdit::textEdited, this, &Ieee754ConverterWidget::onSignedIntInputEdited);
    connect(unsignedEdit_, &QLineEdit::textEdited, this, &Ieee754ConverterWidget::onUnsignedIntInputEdited);

    twoColInputGrid_ = false;
    applyResponsiveInputGrid(true);
    mainLayout->addLayout(inputGridLayout_);

    inputHintLabel_ = new QLabel(this);
    inputHintLabel_->setWordWrap(true);
    inputHintLabel_->setText(tr("Editing any field instantly derives all others in real-time."));
    mainLayout->addWidget(inputHintLabel_);
}

void Ieee754ConverterWidget::setupMatrixSection(QVBoxLayout* mainLayout)
{
    matrixTitleLabel_ = createSectionHeader(tr("Four-Endian Live Matrix (Modbus Permutations)"), this);
    mainLayout->addWidget(matrixTitleLabel_);

    matrixTable_ = new QTableWidget(4, 7, this);
    matrixTable_->setObjectName(QStringLiteral("ieeeMatrixTable"));
    matrixTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    matrixTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    matrixTable_->setSelectionMode(QAbstractItemView::SingleSelection);
    matrixTable_->setAlternatingRowColors(true);
    matrixTable_->verticalHeader()->setVisible(false);
    matrixTable_->horizontalHeader()->setStretchLastSection(false);
    matrixTable_->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    matrixTable_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    matrixTable_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    mainLayout->addWidget(matrixTable_);
}

void Ieee754ConverterWidget::setupBitfieldSection(QVBoxLayout* mainLayout)
{
    bitfieldTitleLabel_ = createSectionHeader(tr("IEEE 754 Binary Bitfield Breakdown"), this);
    mainLayout->addWidget(bitfieldTitleLabel_);

    binaryFullLabel_ = new QLabel(this);
    QFont monoBold = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    monoBold.setBold(true);
    binaryFullLabel_->setFont(monoBold);
    binaryFullLabel_->setWordWrap(true);
    binaryFullLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    mainLayout->addWidget(binaryFullLabel_);

    auto* badgesLayout = new common::FlowLayout(0, 8, 6);
    signBitLabel_ = new QLabel(this);
    signBitLabel_->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    expBitsLabel_ = new QLabel(this);
    expBitsLabel_->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    fracBitsLabel_ = new QLabel(this);
    fracBitsLabel_->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    badgesLayout->addWidget(signBitLabel_);
    badgesLayout->addWidget(expBitsLabel_);
    badgesLayout->addWidget(fracBitsLabel_);
    mainLayout->addLayout(badgesLayout);

    formulaLabel_ = new QLabel(this);
    formulaLabel_->setWordWrap(true);
    formulaLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    mainLayout->addWidget(formulaLabel_);
}

void Ieee754ConverterWidget::applyResponsiveInputGrid(bool twoColumns)
{
    if (!inputGridLayout_ || twoColumns == twoColInputGrid_) return;
    twoColInputGrid_ = twoColumns;

    for (QWidget* w : QList<QWidget*>{floatLabel_, floatEdit_, hexLabel_, hexEdit_,
                                      signedLabel_, signedEdit_, unsignedLabel_, unsignedEdit_}) {
        inputGridLayout_->removeWidget(w);
    }

    if (twoColumns) {
        inputGridLayout_->addWidget(floatLabel_, 0, 0);
        inputGridLayout_->addWidget(floatEdit_, 0, 1);
        inputGridLayout_->addWidget(hexLabel_, 0, 2);
        inputGridLayout_->addWidget(hexEdit_, 0, 3);
        inputGridLayout_->addWidget(signedLabel_, 1, 0);
        inputGridLayout_->addWidget(signedEdit_, 1, 1);
        inputGridLayout_->addWidget(unsignedLabel_, 1, 2);
        inputGridLayout_->addWidget(unsignedEdit_, 1, 3);
        inputGridLayout_->setColumnStretch(1, 1);
        inputGridLayout_->setColumnStretch(3, 1);
        inputGridLayout_->setColumnStretch(4, 1);
    } else {
        inputGridLayout_->addWidget(floatLabel_, 0, 0);
        inputGridLayout_->addWidget(floatEdit_, 0, 1);
        inputGridLayout_->addWidget(hexLabel_, 1, 0);
        inputGridLayout_->addWidget(hexEdit_, 1, 1);
        inputGridLayout_->addWidget(signedLabel_, 2, 0);
        inputGridLayout_->addWidget(signedEdit_, 2, 1);
        inputGridLayout_->addWidget(unsignedLabel_, 3, 0);
        inputGridLayout_->addWidget(unsignedEdit_, 3, 1);
        inputGridLayout_->setColumnStretch(1, 1);
        inputGridLayout_->setColumnStretch(3, 0);
        inputGridLayout_->setColumnStretch(4, 0);
    }
}

void Ieee754ConverterWidget::updateAdaptiveLayout()
{
    const int w = width();
    if (w > 0) {
        const bool nextTwoCol = twoColInputGrid_
            ? (w >= kInputTwoColEnterWidth - kInputWrapHysteresisPx)
            : (w >= kInputTwoColEnterWidth);
        applyResponsiveInputGrid(nextTwoCol);
    }
    updateMatrixColumnWidths();
    updateMatrixTableHeight();
}

void Ieee754ConverterWidget::applyThemeStyles()
{
    const QPalette& pal = palette();
    const bool dark = common::theme_ui::isDarkPalette(pal);

    const QString presetStyle = common::theme_ui::neutralActionStyleSheet(pal);
    for (QPushButton* btn : presetButtons_) {
        if (btn) btn->setStyleSheet(presetStyle);
    }
    for (QPushButton* btn : matrixTable_ ? matrixTable_->findChildren<QPushButton*>() : QList<QPushButton*>{}) {
        btn->setStyleSheet(presetStyle);
    }

    if (signBitLabel_) signBitLabel_->setStyleSheet(badgeStyleSheet(common::theme_ui::infoTextColor(pal), dark));
    if (expBitsLabel_) expBitsLabel_->setStyleSheet(badgeStyleSheet(common::theme_ui::successTextColor(pal), dark));
    if (fracBitsLabel_) fracBitsLabel_->setStyleSheet(badgeStyleSheet(common::theme_ui::warningTextColor(pal), dark));
    if (formulaLabel_) formulaLabel_->setStyleSheet(common::theme_ui::colorTextStyleSheet(common::theme_ui::mutedTextColor(pal)));

    if (errorField_) {
        errorField_->setStyleSheet(common::theme_ui::inputErrorBorderStyleSheet(pal, QStringLiteral("QLineEdit")));
        if (inputHintLabel_) {
            inputHintLabel_->setStyleSheet(common::theme_ui::colorTextStyleSheet(common::theme_ui::errorTextColor(pal)));
        }
    } else if (inputHintLabel_) {
        inputHintLabel_->setStyleSheet(common::theme_ui::colorTextStyleSheet(common::theme_ui::mutedTextColor(pal)));
    }
}

void Ieee754ConverterWidget::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    updateAdaptiveLayout();
}

void Ieee754ConverterWidget::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::LanguageChange) {
        retranslateUi();
    } else if (event->type() == QEvent::PaletteChange) {
        applyThemeStyles();
        updateBitfieldBreakdown();
    }
    QWidget::changeEvent(event);
}

void Ieee754ConverterWidget::retranslateUi()
{
    if (precisionTitleLabel_) precisionTitleLabel_->setText(tr("Precision"));
    if (radioFloat32_) radioFloat32_->setText(tr("Float32 (32-bit, 2 Regs)"));
    if (radioFloat64_) radioFloat64_->setText(tr("Float64 (64-bit, 4 Regs)"));
    if (presetsTitleLabel_) presetsTitleLabel_->setText(tr("Quick Presets"));
    if (maxNormalBtn_) maxNormalBtn_->setText(tr("Max Normal"));
    if (infBtn_) infBtn_->setText(tr("+Infinity"));
    if (nanBtn_) nanBtn_->setText(tr("NaN"));
    if (inputTitleLabel_) inputTitleLabel_->setText(tr("Interactive Inputs (Two-Way Live Sync)"));
    if (floatLabel_) floatLabel_->setText(tr("Floating Point:"));
    if (hexLabel_) hexLabel_->setText(tr("Hex (Big-Endian):"));
    if (signedLabel_) signedLabel_->setText(precision_ == Precision::Float32 ? tr("Signed Int32:") : tr("Signed Int64:"));
    if (unsignedLabel_) unsignedLabel_->setText(precision_ == Precision::Float32 ? tr("Unsigned UInt32:") : tr("Unsigned UInt64:"));
    if (inputHintLabel_ && !errorField_) {
        inputHintLabel_->setText(tr("Editing any field instantly derives all others in real-time."));
    }
    if (matrixTitleLabel_) matrixTitleLabel_->setText(tr("Four-Endian Live Matrix (Modbus Permutations)"));
    if (bitfieldTitleLabel_) bitfieldTitleLabel_->setText(tr("IEEE 754 Binary Bitfield Breakdown"));

    if (matrixTable_) {
        matrixTable_->setHorizontalHeaderLabels({
            tr("Endian Order"),
            tr("Raw Hex"),
            tr("Modbus Register Words"),
            tr("Floating Value"),
            tr("Signed Int"),
            tr("Unsigned Int"),
            tr("Actions")
        });
        for (int c = 0; c < matrixTable_->columnCount(); ++c) {
            matrixTable_->horizontalHeader()->setSectionResizeMode(c, QHeaderView::ResizeToContents);
        }
    }

    updateMatrixTable();
    updateBitfieldBreakdown();
}

void Ieee754ConverterWidget::onPrecisionChanged(int id)
{
    if (id == 0) {
        precision_ = Precision::Float32;
        // Clamp rawData_ to 32-bit representation of 123.456f
        float fVal = 123.456f;
        uint32_t u32 = 0;
        std::memcpy(&u32, &fVal, 4);
        rawData_ = u32;
    } else {
        precision_ = Precision::Float64;
        double dVal = 123.456;
        uint64_t u64 = 0;
        std::memcpy(&u64, &dVal, 8);
        rawData_ = u64;
    }

    if (signedLabel_) signedLabel_->setText(precision_ == Precision::Float32 ? tr("Signed Int32:") : tr("Signed Int64:"));
    if (unsignedLabel_) unsignedLabel_->setText(precision_ == Precision::Float32 ? tr("Unsigned UInt32:") : tr("Unsigned UInt64:"));

    updateAllViewsFromRaw();
}

void Ieee754ConverterWidget::onFloatInputEdited()
{
    if (isSyncing_) return;
    isSyncing_ = true;

    const QString text = floatEdit_->text().trimmed();
    uint64_t parsedRaw = 0;
    const bool ok = tryParseFloatText(text, precision_ == Precision::Float32, &parsedRaw);

    if (ok) {
        rawData_ = parsedRaw;
        clearInputValidationErrors();
        // Keep floatEdit_ as is to preserve user typing, update remaining controls
        uint8_t bytes[8];
        if (precision_ == Precision::Float32) {
            bytes[0] = static_cast<uint8_t>((rawData_ >> 24) & 0xFF);
            bytes[1] = static_cast<uint8_t>((rawData_ >> 16) & 0xFF);
            bytes[2] = static_cast<uint8_t>((rawData_ >> 8) & 0xFF);
            bytes[3] = static_cast<uint8_t>(rawData_ & 0xFF);
            hexEdit_->setText(rawHexFormatted(bytes, 4));
            int32_t s32 = 0;
            std::memcpy(&s32, &rawData_, 4);
            signedEdit_->setText(QString::number(s32));
            unsignedEdit_->setText(QString::number(static_cast<uint32_t>(rawData_)));
        } else {
            for (int i = 0; i < 8; ++i) {
                bytes[i] = static_cast<uint8_t>((rawData_ >> ((7 - i) * 8)) & 0xFF);
            }
            hexEdit_->setText(rawHexFormatted(bytes, 8));
            int64_t s64 = 0;
            std::memcpy(&s64, &rawData_, 8);
            signedEdit_->setText(QString::number(s64));
            unsignedEdit_->setText(QString::number(rawData_));
        }

        updateMatrixTable();
        updateBitfieldBreakdown();
    } else {
        setFieldValidationError(floatEdit_, tr("Invalid floating-point value (use finite number, nan, inf, or -inf)."));
    }

    isSyncing_ = false;
}

void Ieee754ConverterWidget::onHexInputEdited()
{
    if (isSyncing_) return;
    isSyncing_ = true;

    QString clean = hexEdit_->text().remove(QLatin1Char(' ')).remove(QStringLiteral("0x"), Qt::CaseInsensitive);
    bool ok = false;

    if (precision_ == Precision::Float32) {
        uint32_t u32 = clean.toUInt(&ok, 16);
        if (ok) {
            rawData_ = u32;
        }
    } else {
        uint64_t u64 = clean.toULongLong(&ok, 16);
        if (ok) {
            rawData_ = u64;
        }
    }

    if (ok) {
        clearInputValidationErrors();
        // Update float, signed, unsigned
        if (precision_ == Precision::Float32) {
            float fVal = 0.0f;
            std::memcpy(&fVal, &rawData_, 4);
            floatEdit_->setText(formatDouble(fVal, 7));
            int32_t s32 = 0;
            std::memcpy(&s32, &rawData_, 4);
            signedEdit_->setText(QString::number(s32));
            unsignedEdit_->setText(QString::number(static_cast<uint32_t>(rawData_)));
        } else {
            double dVal = 0.0;
            std::memcpy(&dVal, &rawData_, 8);
            floatEdit_->setText(formatDouble(dVal, 15));
            int64_t s64 = 0;
            std::memcpy(&s64, &rawData_, 8);
            signedEdit_->setText(QString::number(s64));
            unsignedEdit_->setText(QString::number(rawData_));
        }

        updateMatrixTable();
        updateBitfieldBreakdown();
    } else {
        setFieldValidationError(
            hexEdit_,
            precision_ == Precision::Float32
                ? tr("Invalid hex value (expected up to 8 hex digits).")
                : tr("Invalid hex value (expected up to 16 hex digits)."));
    }

    isSyncing_ = false;
}

void Ieee754ConverterWidget::onSignedIntInputEdited()
{
    if (isSyncing_) return;
    isSyncing_ = true;

    bool ok = false;
    if (precision_ == Precision::Float32) {
        int32_t s32 = signedEdit_->text().trimmed().toInt(&ok);
        if (ok) {
            uint32_t u32 = 0;
            std::memcpy(&u32, &s32, 4);
            rawData_ = u32;
        }
    } else {
        int64_t s64 = signedEdit_->text().trimmed().toLongLong(&ok);
        if (ok) {
            uint64_t u64 = 0;
            std::memcpy(&u64, &s64, 8);
            rawData_ = u64;
        }
    }

    if (ok) {
        clearInputValidationErrors();
        updateInputFields();
        updateMatrixTable();
        updateBitfieldBreakdown();
    } else {
        setFieldValidationError(
            signedEdit_,
            precision_ == Precision::Float32
                ? tr("Invalid signed 32-bit integer.")
                : tr("Invalid signed 64-bit integer."));
    }

    isSyncing_ = false;
}

void Ieee754ConverterWidget::onUnsignedIntInputEdited()
{
    if (isSyncing_) return;
    isSyncing_ = true;

    bool ok = false;
    if (precision_ == Precision::Float32) {
        uint32_t u32 = unsignedEdit_->text().trimmed().toUInt(&ok);
        if (ok) {
            rawData_ = u32;
        }
    } else {
        uint64_t u64 = unsignedEdit_->text().trimmed().toULongLong(&ok);
        if (ok) {
            rawData_ = u64;
        }
    }

    if (ok) {
        clearInputValidationErrors();
        updateInputFields();
        updateMatrixTable();
        updateBitfieldBreakdown();
    } else {
        setFieldValidationError(
            unsignedEdit_,
            precision_ == Precision::Float32
                ? tr("Invalid unsigned 32-bit integer.")
                : tr("Invalid unsigned 64-bit integer."));
    }

    isSyncing_ = false;
}

void Ieee754ConverterWidget::onPresetClicked(double value, bool isSpecial, uint64_t specialRaw)
{
    if (isSpecial) {
        rawData_ = specialRaw;
    } else if (precision_ == Precision::Float32) {
        float f = static_cast<float>(value);
        uint32_t u32 = 0;
        std::memcpy(&u32, &f, 4);
        rawData_ = u32;
    } else {
        uint64_t u64 = 0;
        std::memcpy(&u64, &value, 8);
        rawData_ = u64;
    }

    updateAllViewsFromRaw();
}

void Ieee754ConverterWidget::updateAllViewsFromRaw()
{
    isSyncing_ = true;
    clearInputValidationErrors();
    updateInputFields();
    updateMatrixTable();
    updateBitfieldBreakdown();
    isSyncing_ = false;
}

void Ieee754ConverterWidget::updateInputFields()
{
    uint8_t bytes[8];
    if (precision_ == Precision::Float32) {
        float fVal = 0.0f;
        std::memcpy(&fVal, &rawData_, 4);
        floatEdit_->setText(formatDouble(fVal, 7));

        bytes[0] = static_cast<uint8_t>((rawData_ >> 24) & 0xFF);
        bytes[1] = static_cast<uint8_t>((rawData_ >> 16) & 0xFF);
        bytes[2] = static_cast<uint8_t>((rawData_ >> 8) & 0xFF);
        bytes[3] = static_cast<uint8_t>(rawData_ & 0xFF);
        hexEdit_->setText(rawHexFormatted(bytes, 4));

        int32_t s32 = 0;
        std::memcpy(&s32, &rawData_, 4);
        signedEdit_->setText(QString::number(s32));
        unsignedEdit_->setText(QString::number(static_cast<uint32_t>(rawData_)));
    } else {
        double dVal = 0.0;
        std::memcpy(&dVal, &rawData_, 8);
        floatEdit_->setText(formatDouble(dVal, 15));

        for (int i = 0; i < 8; ++i) {
            bytes[i] = static_cast<uint8_t>((rawData_ >> ((7 - i) * 8)) & 0xFF);
        }
        hexEdit_->setText(rawHexFormatted(bytes, 8));

        int64_t s64 = 0;
        std::memcpy(&s64, &rawData_, 8);
        signedEdit_->setText(QString::number(s64));
        unsignedEdit_->setText(QString::number(rawData_));
    }
}

void Ieee754ConverterWidget::updateMatrixTable()
{
    if (!matrixTable_) return;

    struct OrderSpec {
        modbus::base::RegisterOrder order;
        QString name;
        QString label;
        QString fullDesc;
    };

    const OrderSpec specs[4] = {
        { modbus::base::RegisterOrder::ABCD, QStringLiteral("ABCD"), tr("Big-Endian"), tr("Big-Endian (Standard / High-Word First)") },
        { modbus::base::RegisterOrder::CDAB, QStringLiteral("CDAB"), tr("Word Swap"), tr("Word Swap (Little-Endian Words / Middle-Endian)") },
        { modbus::base::RegisterOrder::BADC, QStringLiteral("BADC"), tr("Byte Swap"), tr("Byte Swap (Word-Level Endian Inversion)") },
        { modbus::base::RegisterOrder::DCBA, QStringLiteral("DCBA"), tr("Little-Endian"), tr("Little-Endian (True Little-Endian / Low-Word First)") }
    };

    uint8_t src[8];
    const int count = (precision_ == Precision::Float32) ? 4 : 8;
    if (precision_ == Precision::Float32) {
        src[0] = static_cast<uint8_t>((rawData_ >> 24) & 0xFF);
        src[1] = static_cast<uint8_t>((rawData_ >> 16) & 0xFF);
        src[2] = static_cast<uint8_t>((rawData_ >> 8) & 0xFF);
        src[3] = static_cast<uint8_t>(rawData_ & 0xFF);
    } else {
        for (int i = 0; i < 8; ++i) {
            src[i] = static_cast<uint8_t>((rawData_ >> ((7 - i) * 8)) & 0xFF);
        }
    }

    const QFont fixedFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    QFont boldFont = matrixTable_->font();
    boldFont.setBold(true);
    const QString btnStyle = common::theme_ui::neutralActionStyleSheet(palette());

    for (int r = 0; r < 4; ++r) {
        uint8_t buf[8];
        if (precision_ == Precision::Float32) {
            modbus::base::rearrangeBytes32(src, buf, specs[r].order);
        } else {
            modbus::base::rearrangeBytes64(src, buf, specs[r].order);
        }

        // Column 0: Order (Compact label with rich tooltip)
        auto* item0 = new QTableWidgetItem(QStringLiteral("%1 (%2)").arg(specs[r].name, specs[r].label));
        item0->setToolTip(QStringLiteral("%1 (%2)").arg(specs[r].name, specs[r].fullDesc));
        item0->setFont(boldFont);
        matrixTable_->setItem(r, 0, item0);

        // Column 1: Hex
        const QString hexStr = rawHexFormatted(buf, count);
        auto* item1 = new QTableWidgetItem(hexStr);
        item1->setFont(fixedFont);
        matrixTable_->setItem(r, 1, item1);

        // Column 2: Words
        QStringList wordsList;
        for (int i = 0; i < count / 2; ++i) {
            uint16_t w = (static_cast<uint16_t>(buf[i * 2]) << 8) | static_cast<uint16_t>(buf[i * 2 + 1]);
            wordsList << QStringLiteral("R%1: %2").arg(i).arg(QString::number(w, 16).toUpper().rightJustified(4, QLatin1Char('0')));
        }
        auto* item2 = new QTableWidgetItem(wordsList.join(QStringLiteral(", ")));
        item2->setFont(fixedFont);
        matrixTable_->setItem(r, 2, item2);

        // Values derived from this permutation
        QString floatStr;
        QString signedStr;
        QString unsignedStr;

        if (precision_ == Precision::Float32) {
            uint32_t uVal = (static_cast<uint32_t>(buf[0]) << 24) |
                            (static_cast<uint32_t>(buf[1]) << 16) |
                            (static_cast<uint32_t>(buf[2]) << 8)  |
                            static_cast<uint32_t>(buf[3]);
            float f = 0.0f;
            std::memcpy(&f, &uVal, 4);
            floatStr = formatDouble(f, 7);
            int32_t s = 0;
            std::memcpy(&s, &uVal, 4);
            signedStr = QString::number(s);
            unsignedStr = QString::number(uVal);
        } else {
            uint64_t uVal = 0;
            for (int i = 0; i < 8; ++i) {
                uVal = (uVal << 8) | static_cast<uint64_t>(buf[i]);
            }
            double d = 0.0;
            std::memcpy(&d, &uVal, 8);
            floatStr = formatDouble(d, 15);
            int64_t s = 0;
            std::memcpy(&s, &uVal, 8);
            signedStr = QString::number(s);
            unsignedStr = QString::number(uVal);
        }

        // Column 3: Float
        auto* item3 = new QTableWidgetItem(floatStr);
        item3->setFont(fixedFont);
        matrixTable_->setItem(r, 3, item3);

        // Column 4: Signed
        auto* item4 = new QTableWidgetItem(signedStr);
        item4->setFont(fixedFont);
        matrixTable_->setItem(r, 4, item4);

        // Column 5: Unsigned
        auto* item5 = new QTableWidgetItem(unsignedStr);
        item5->setFont(fixedFont);
        matrixTable_->setItem(r, 5, item5);

        // Column 6: Action Buttons (natural width, never stretched)
        auto* actionContainer = new QWidget(matrixTable_);
        auto* actionLayout = new QHBoxLayout(actionContainer);
        actionLayout->setContentsMargins(4, 2, 4, 2);
        actionLayout->setSpacing(4);

        auto* copyHexBtn = new QPushButton(tr("Copy Hex"), actionContainer);
        copyHexBtn->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
        copyHexBtn->setMinimumHeight(24);
        copyHexBtn->setStyleSheet(btnStyle);
        copyHexBtn->setToolTip(tr("Copy Hex formatted bytes"));
        connect(copyHexBtn, &QPushButton::clicked, this, [this, r]() { onCopyHexClicked(r); });
        actionLayout->addWidget(copyHexBtn);

        auto* copyWordsBtn = new QPushButton(tr("Copy Words"), actionContainer);
        copyWordsBtn->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
        copyWordsBtn->setMinimumHeight(24);
        copyWordsBtn->setStyleSheet(btnStyle);
        copyWordsBtn->setToolTip(tr("Copy Modbus Register Words"));
        connect(copyWordsBtn, &QPushButton::clicked, this, [this, r]() { onCopyWordsClicked(r); });
        actionLayout->addWidget(copyWordsBtn);

        matrixTable_->setCellWidget(r, 6, actionContainer);
    }

    updateMatrixColumnWidths();
    updateMatrixTableHeight();
}

void Ieee754ConverterWidget::updateMatrixColumnWidths()
{
    if (!matrixTable_) return;
    QHeaderView* header = matrixTable_->horizontalHeader();
    header->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    matrixTable_->resizeColumnsToContents();

    int totalNaturalWidth = 0;
    for (int c = 0; c < matrixTable_->columnCount(); ++c) {
        totalNaturalWidth += matrixTable_->columnWidth(c);
    }
    const int viewportWidth = matrixTable_->viewport()->width();
    if (viewportWidth > totalNaturalWidth) {
        header->setSectionResizeMode(3, QHeaderView::Stretch);
    }
}

void Ieee754ConverterWidget::updateMatrixTableHeight()
{
    if (!matrixTable_) return;
    matrixTable_->resizeRowsToContents();
    const int headerH = matrixTable_->horizontalHeader()->isVisible()
        ? matrixTable_->horizontalHeader()->sizeHint().height() : 0;
    int rowsH = 0;
    for (int r = 0; r < matrixTable_->rowCount(); ++r) {
        rowsH += std::max(matrixTable_->rowHeight(r), 28);
    }
    const int scrollH = matrixTable_->horizontalScrollBar()->isVisible()
        ? matrixTable_->horizontalScrollBar()->sizeHint().height() : 0;
    const int totalH = headerH + rowsH + matrixTable_->frameWidth() * 2 + scrollH + 4;
    matrixTable_->setFixedHeight(std::max(120, totalH));
}

void Ieee754ConverterWidget::clearInputValidationErrors()
{
    errorField_ = nullptr;
    errorReason_.clear();
    const QPalette& pal = palette();
    for (QLineEdit* edit : {floatEdit_, hexEdit_, signedEdit_, unsignedEdit_}) {
        if (edit) {
            edit->setStyleSheet(QString());
            edit->setToolTip(QString());
        }
    }
    if (inputHintLabel_) {
        inputHintLabel_->setStyleSheet(common::theme_ui::colorTextStyleSheet(common::theme_ui::mutedTextColor(pal)));
        inputHintLabel_->setText(tr("Editing any field instantly derives all others in real-time."));
    }
}

void Ieee754ConverterWidget::setFieldValidationError(QLineEdit* edit, const QString& reason)
{
    clearInputValidationErrors();
    errorField_ = edit;
    errorReason_ = reason;
    const QPalette& pal = palette();
    if (edit) {
        edit->setStyleSheet(common::theme_ui::inputErrorBorderStyleSheet(pal, QStringLiteral("QLineEdit")));
        edit->setToolTip(reason);
    }
    if (inputHintLabel_) {
        inputHintLabel_->setStyleSheet(common::theme_ui::colorTextStyleSheet(common::theme_ui::errorTextColor(pal)));
        inputHintLabel_->setText(reason);
    }
}

void Ieee754ConverterWidget::updateBitfieldBreakdown()
{
    if (!binaryFullLabel_ || !signBitLabel_ || !expBitsLabel_ || !fracBitsLabel_ || !formulaLabel_) {
        return;
    }
    if (precision_ == Precision::Float32) {
        updateFloat32Bitfield();
    } else {
        updateFloat64Bitfield();
    }
}

void Ieee754ConverterWidget::updateFloat32Bitfield()
{
    const uint32_t u32 = static_cast<uint32_t>(rawData_);
    const uint32_t sign = (u32 >> 31) & 0x01;
    const uint32_t exp = (u32 >> 23) & 0xFF;
    const uint32_t frac = u32 & 0x7FFFFF;

    const QString binSign = QString::number(sign, 2);
    const QString binExp = QString::number(exp, 2).rightJustified(8, QLatin1Char('0'));
    const QString binFrac = QString::number(frac, 2).rightJustified(23, QLatin1Char('0'));
    const QPalette& pal = palette();
    const QString signHex = common::theme_ui::infoTextColor(pal).name(QColor::HexRgb);
    const QString expHex = common::theme_ui::successTextColor(pal).name(QColor::HexRgb);
    const QString fracColorHex = common::theme_ui::warningTextColor(pal).name(QColor::HexRgb);
    binaryFullLabel_->setText(QStringLiteral("<span style='color: %1;'>%2</span> "
                                             "<span style='color: %3;'>%4</span> "
                                             "<span style='color: %5;'>%6</span>")
                                  .arg(signHex, binSign, expHex, binExp, fracColorHex, binFrac));
    signBitLabel_->setText(tr("Sign [Bit 31]: %1 (%2)").arg(sign).arg(sign == 0 ? tr("Positive +") : tr("Negative -")));

    if (exp == 0xFF) {
        expBitsLabel_->setText(tr("Exp [Bits 30-23]: 0xFF (Special: %1)").arg(frac == 0 ? tr("Infinity") : tr("NaN")));
    } else if (exp == 0) {
        expBitsLabel_->setText(tr("Exp [Bits 30-23]: 0 (Subnormal, 2^-126)"));
    } else {
        expBitsLabel_->setText(tr("Exp [Bits 30-23]: %1 (Actual: %1 - 127 = %2, 2^%2)")
                                   .arg(exp).arg(static_cast<int>(exp) - 127));
    }

    double fracVal = 0.0;
    for (int i = 0; i < 23; ++i) {
        if ((frac >> (22 - i)) & 1) fracVal += std::pow(2.0, -(i + 1));
    }
    const double significand = (exp == 0) ? fracVal : (1.0 + fracVal);
    const QString fracHex = QString::number(frac, 16).toUpper();
    fracBitsLabel_->setText(tr("Mantissa [Bits 22-0]: %1 (Significand: %2)")
                                .arg(fracHex.rightJustified(6, QLatin1Char('0'))).arg(significand, 0, 'g', 8));

    float fVal = 0.0f;
    std::memcpy(&fVal, &rawData_, 4);
    if (exp == 0xFF) {
        formulaLabel_->setText(frac == 0
            ? tr("Formula: (-1)^%1 × ∞ = %2").arg(sign).arg(formatDouble(fVal, 7))
            : tr("Formula: NaN (Exp = 0xFF, Frac = 0x%1 ≠ 0)").arg(fracHex));
    } else if (exp == 0) {
        formulaLabel_->setText(frac == 0
            ? tr("Formula: (-1)^%1 × 0 = %2").arg(sign).arg(sign == 0 ? QStringLiteral("0") : QStringLiteral("-0"))
            : tr("Formula: (-1)^%1 × 2^(-126) × (0 + 0x%2/2^23) = %3").arg(sign).arg(fracHex).arg(formatDouble(fVal, 7)));
    } else {
        formulaLabel_->setText(tr("Formula: (-1)^%1 × 2^(%2 - 127) × (1 + 0x%3/2^23) = %4")
                                   .arg(sign).arg(exp).arg(fracHex).arg(formatDouble(fVal, 7)));
    }
}

void Ieee754ConverterWidget::updateFloat64Bitfield()
{
    const uint64_t u64 = rawData_;
    const uint64_t sign = (u64 >> 63) & 0x01;
    const uint64_t exp = (u64 >> 52) & 0x7FF;
    const uint64_t frac = u64 & 0x000FFFFFFFFFFFFFULL;

    const QString binSign = QString::number(sign, 2);
    const QString binExp = QString::number(exp, 2).rightJustified(11, QLatin1Char('0'));
    const QString binFrac = QString::number(frac, 2).rightJustified(52, QLatin1Char('0'));
    const QPalette& pal = palette();
    const QString signHex = common::theme_ui::infoTextColor(pal).name(QColor::HexRgb);
    const QString expHex = common::theme_ui::successTextColor(pal).name(QColor::HexRgb);
    const QString fracColorHex = common::theme_ui::warningTextColor(pal).name(QColor::HexRgb);
    binaryFullLabel_->setText(QStringLiteral("<span style='color: %1;'>%2</span> "
                                             "<span style='color: %3;'>%4</span> "
                                             "<span style='color: %5;'>%6</span>")
                                  .arg(signHex, binSign, expHex, binExp, fracColorHex, binFrac));
    signBitLabel_->setText(tr("Sign [Bit 63]: %1 (%2)").arg(sign).arg(sign == 0 ? tr("Positive +") : tr("Negative -")));

    if (exp == 0x7FF) {
        expBitsLabel_->setText(tr("Exp [Bits 62-52]: 0x7FF (Special: %1)").arg(frac == 0 ? tr("Infinity") : tr("NaN")));
    } else if (exp == 0) {
        expBitsLabel_->setText(tr("Exp [Bits 62-52]: 0 (Subnormal, 2^-1022)"));
    } else {
        expBitsLabel_->setText(tr("Exp [Bits 62-52]: %1 (Actual: %1 - 1023 = %2, 2^%2)")
                                   .arg(exp).arg(static_cast<int>(exp) - 1023));
    }

    double fracVal = 0.0;
    for (int i = 0; i < 52; ++i) {
        if ((frac >> (51 - i)) & 1) fracVal += std::pow(2.0, -(i + 1));
    }
    const double significand = (exp == 0) ? fracVal : (1.0 + fracVal);
    const QString fracHex = QString::number(frac, 16).toUpper();
    fracBitsLabel_->setText(tr("Mantissa [Bits 51-0]: %1 (Significand: %2)")
                                .arg(fracHex.rightJustified(13, QLatin1Char('0'))).arg(significand, 0, 'g', 15));

    double dVal = 0.0;
    std::memcpy(&dVal, &rawData_, 8);
    if (exp == 0x7FF) {
        formulaLabel_->setText(frac == 0
            ? tr("Formula: (-1)^%1 × ∞ = %2").arg(sign).arg(formatDouble(dVal, 15))
            : tr("Formula: NaN (Exp = 0x7FF, Frac = 0x%1 ≠ 0)").arg(fracHex));
    } else if (exp == 0) {
        formulaLabel_->setText(frac == 0
            ? tr("Formula: (-1)^%1 × 0 = %2").arg(sign).arg(sign == 0 ? QStringLiteral("0") : QStringLiteral("-0"))
            : tr("Formula: (-1)^%1 × 2^(-1022) × (0 + 0x%2/2^52) = %3").arg(sign).arg(fracHex).arg(formatDouble(dVal, 15)));
    } else {
        formulaLabel_->setText(tr("Formula: (-1)^%1 × 2^(%2 - 1023) × (1 + Frac) = %3")
                                   .arg(sign).arg(exp).arg(formatDouble(dVal, 15)));
    }
}

void Ieee754ConverterWidget::onCopyHexClicked(int row)
{
    if (!matrixTable_ || row < 0 || row >= matrixTable_->rowCount()) return;
    const auto* item = matrixTable_->item(row, 1);
    if (item) {
        copyToClipboard(item->text(), tr("Copied Hex: %1").arg(item->text()));
    }
}

void Ieee754ConverterWidget::onCopyWordsClicked(int row)
{
    if (!matrixTable_ || row < 0 || row >= matrixTable_->rowCount()) return;
    const auto* item = matrixTable_->item(row, 2);
    if (item) {
        copyToClipboard(item->text(), tr("Copied Register Words: %1").arg(item->text()));
    }
}

void Ieee754ConverterWidget::copyToClipboard(const QString& text, const QString& successMsg)
{
    auto* clipboard = QGuiApplication::clipboard();
    if (clipboard) {
        clipboard->setText(text);
    }
    emit copiedToClipboard(text);
    if (isVisible()) {
        QToolTip::showText(QCursor::pos(), successMsg, this, {}, 2000);
    }
}

QString Ieee754ConverterWidget::formatBinaryWithSpaces(uint64_t val, int bitCount) const
{
    QString s = QString::number(val, 2).rightJustified(bitCount, QLatin1Char('0'));
    QString result;
    for (int i = 0; i < s.length(); ++i) {
        if (i > 0 && i % 4 == 0) result.append(QLatin1Char(' '));
        result.append(s[i]);
    }
    return result;
}

QString Ieee754ConverterWidget::rawHexFormatted(const uint8_t* bytes, int count) const
{
    QStringList parts;
    for (int i = 0; i < count; ++i) {
        parts << QString::number(bytes[i], 16).toUpper().rightJustified(2, QLatin1Char('0'));
    }
    return parts.join(QLatin1Char(' '));
}

} // namespace ui::views::converter
