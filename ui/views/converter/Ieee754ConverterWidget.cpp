// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "views/converter/Ieee754ConverterWidget.h"
#include "common/FlowLayout.h"
#include "common/ThemeUi.h"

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
#include <limits>

namespace ui::views::converter {

namespace {

namespace model = ::modbus::analyzer::ieee754;

constexpr int kInputTwoColEnterWidth = 580;
constexpr int kInputWrapHysteresisPx = 24;
constexpr int kInputMaxWidthFloat32 = 220;
constexpr int kInputMaxWidthFloat64 = 270;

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

} // namespace

Ieee754ConverterWidget::Ieee754ConverterWidget(QWidget* parent)
    : QWidget(parent),
      rawData_(model::defaultRawData(model::Precision::Float32)) {
    setupUi();
    applyThemeStyles();
    renderSnapshot(model::buildSnapshot(rawData_, modelPrecision()));
}

void Ieee754ConverterWidget::setupUi() {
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

void Ieee754ConverterWidget::setupPrecisionSection(QVBoxLayout* mainLayout) {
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

void Ieee754ConverterWidget::setupPresetsSection(QVBoxLayout* mainLayout) {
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

void Ieee754ConverterWidget::setupInputSection(QVBoxLayout* mainLayout) {
    inputTitleLabel_ = createSectionHeader(tr("Interactive Inputs (Two-Way Live Sync)"), this);
    mainLayout->addWidget(inputTitleLabel_);

    inputGridLayout_ = new QGridLayout();
    inputGridLayout_->setContentsMargins(0, 0, 0, 0);
    inputGridLayout_->setHorizontalSpacing(10);
    inputGridLayout_->setVerticalSpacing(6);

    auto configureEdit = [this](const QString& placeholder) -> QLineEdit* {
        auto* edit = new QLineEdit(this);
        edit->setPlaceholderText(placeholder);
        edit->setMinimumWidth(150);
        edit->setMaximumWidth(kInputMaxWidthFloat32);
        edit->setMinimumHeight(28);
        edit->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        return edit;
    };
    auto makeInputLabel = [this](const QString& text) -> QLabel* {
        auto* label = new QLabel(text, this);
        label->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
        return label;
    };

    floatLabel_ = makeInputLabel(tr("Floating Point:"));
    floatEdit_ = configureEdit(tr("e.g. 123.456, -1.0, 1e-5, NaN, Inf"));
    hexLabel_ = makeInputLabel(tr("Hex (Big-Endian):"));
    hexEdit_ = configureEdit(tr("e.g. 42 F6 E9 79 or 42F6E979"));
    signedLabel_ = makeInputLabel(tr("Signed Integer:"));
    signedEdit_ = configureEdit({});
    unsignedLabel_ = makeInputLabel(tr("Unsigned Integer:"));
    unsignedEdit_ = configureEdit({});

    connect(floatEdit_, &QLineEdit::textEdited, this, [this]() {
        handleFieldEdited(floatEdit_, model::InputField::FloatText);
    });
    connect(hexEdit_, &QLineEdit::textEdited, this, [this]() {
        handleFieldEdited(hexEdit_, model::InputField::HexText);
    });
    connect(signedEdit_, &QLineEdit::textEdited, this, [this]() {
        handleFieldEdited(signedEdit_, model::InputField::SignedIntText);
    });
    connect(unsignedEdit_, &QLineEdit::textEdited, this, [this]() {
        handleFieldEdited(unsignedEdit_, model::InputField::UnsignedIntText);
    });

    twoColInputGrid_ = false;
    applyResponsiveInputGrid(true);
    mainLayout->addLayout(inputGridLayout_);

    inputHintLabel_ = new QLabel(this);
    inputHintLabel_->setWordWrap(true);
    inputHintLabel_->setText(tr("Editing any field instantly derives all others in real-time."));
    mainLayout->addWidget(inputHintLabel_);
}

void Ieee754ConverterWidget::setupMatrixSection(QVBoxLayout* mainLayout) {
    auto* matrixHeaderRow = new QHBoxLayout();
    matrixHeaderRow->setContentsMargins(0, 0, 0, 0);
    matrixHeaderRow->setSpacing(8);
    matrixTitleLabel_ = createSectionHeader(tr("Four-Endian Live Matrix (Modbus Permutations)"), this);
    matrixHeaderRow->addWidget(matrixTitleLabel_);
    matrixHeaderRow->addStretch(1);

    showIntColsBtn_ = new QPushButton(tr("+ Int Cols"), this);
    showIntColsBtn_->setObjectName(QStringLiteral("ieeeShowIntColsBtn"));
    showIntColsBtn_->setCheckable(true);
    showIntColsBtn_->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    showIntColsBtn_->setMinimumHeight(24);
    showIntColsBtn_->setVisible(false);
    connect(showIntColsBtn_, &QPushButton::toggled, this, [this](bool checked) {
        userShowIntCols_ = checked;
        updateMatrixColumnWidths();
        updateMatrixTableHeight();
    });
    matrixHeaderRow->addWidget(showIntColsBtn_);
    mainLayout->addLayout(matrixHeaderRow);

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

void Ieee754ConverterWidget::setupBitfieldSection(QVBoxLayout* mainLayout) {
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

void Ieee754ConverterWidget::applyResponsiveInputGrid(bool twoColumns) {
    if (!inputGridLayout_ || twoColumns == twoColInputGrid_) return;
    twoColInputGrid_ = twoColumns;

    for (QWidget* w : QList<QWidget*>{floatLabel_, floatEdit_, hexLabel_, hexEdit_,
                                      signedLabel_, signedEdit_, unsignedLabel_, unsignedEdit_}) {
        inputGridLayout_->removeWidget(w);
    }

    if (twoColumns) {
        inputGridLayout_->addWidget(floatLabel_, 0, 0);
        inputGridLayout_->addWidget(floatEdit_, 0, 1, Qt::AlignLeft | Qt::AlignVCenter);
        inputGridLayout_->addWidget(hexLabel_, 0, 2);
        inputGridLayout_->addWidget(hexEdit_, 0, 3, Qt::AlignLeft | Qt::AlignVCenter);
        inputGridLayout_->addWidget(signedLabel_, 1, 0);
        inputGridLayout_->addWidget(signedEdit_, 1, 1, Qt::AlignLeft | Qt::AlignVCenter);
        inputGridLayout_->addWidget(unsignedLabel_, 1, 2);
        inputGridLayout_->addWidget(unsignedEdit_, 1, 3, Qt::AlignLeft | Qt::AlignVCenter);
        inputGridLayout_->setColumnStretch(1, 0);
        inputGridLayout_->setColumnStretch(2, 0);
        inputGridLayout_->setColumnStretch(3, 0);
        inputGridLayout_->setColumnStretch(4, 1);
    } else {
        inputGridLayout_->addWidget(floatLabel_, 0, 0);
        inputGridLayout_->addWidget(floatEdit_, 0, 1, Qt::AlignLeft | Qt::AlignVCenter);
        inputGridLayout_->addWidget(hexLabel_, 1, 0);
        inputGridLayout_->addWidget(hexEdit_, 1, 1, Qt::AlignLeft | Qt::AlignVCenter);
        inputGridLayout_->addWidget(signedLabel_, 2, 0);
        inputGridLayout_->addWidget(signedEdit_, 2, 1, Qt::AlignLeft | Qt::AlignVCenter);
        inputGridLayout_->addWidget(unsignedLabel_, 3, 0);
        inputGridLayout_->addWidget(unsignedEdit_, 3, 1, Qt::AlignLeft | Qt::AlignVCenter);
        inputGridLayout_->setColumnStretch(1, 0);
        inputGridLayout_->setColumnStretch(2, 1);
        inputGridLayout_->setColumnStretch(3, 0);
        inputGridLayout_->setColumnStretch(4, 0);
    }
}

void Ieee754ConverterWidget::updateAdaptiveLayout() {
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

void Ieee754ConverterWidget::applyThemeStyles() {
    const QPalette& pal = palette();
    const bool dark = common::theme_ui::isDarkPalette(pal);
    const QString presetStyle = common::theme_ui::neutralActionStyleSheet(pal);

    for (QPushButton* btn : presetButtons_) {
        if (btn) btn->setStyleSheet(presetStyle);
    }
    if (showIntColsBtn_) {
        showIntColsBtn_->setStyleSheet(
            common::theme_ui::checkableToggleStyleSheet(pal, common::theme_ui::ToggleTone::Info));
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

void Ieee754ConverterWidget::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    updateAdaptiveLayout();
}

void Ieee754ConverterWidget::changeEvent(QEvent* event) {
    if (event->type() == QEvent::LanguageChange) {
        retranslateUi();
    } else if (event->type() == QEvent::PaletteChange) {
        applyThemeStyles();
        renderBitfield(model::buildSnapshot(rawData_, modelPrecision()).bitfield);
    }
    QWidget::changeEvent(event);
}

void Ieee754ConverterWidget::retranslateUi() {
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
    if (showIntColsBtn_) {
        showIntColsBtn_->setText(tr("+ Int Cols"));
        showIntColsBtn_->setToolTip(tr("Show or hide Signed/Unsigned integer columns when space is narrow"));
    }
    if (bitfieldTitleLabel_) bitfieldTitleLabel_->setText(tr("IEEE 754 Binary Bitfield Breakdown"));

    if (matrixTable_) {
        matrixTable_->setHorizontalHeaderLabels({
            tr("Endian Order"), tr("Raw Hex"), tr("Register Words"),
            tr("Floating Value"), tr("Signed Int"), tr("Unsigned Int"), tr("Actions")
        });
        for (int c = 0; c < matrixTable_->columnCount(); ++c) {
            matrixTable_->horizontalHeader()->setSectionResizeMode(c, QHeaderView::ResizeToContents);
        }
    }

    updateInputFieldWidths();
    const auto snap = model::buildSnapshot(rawData_, modelPrecision());
    for (int r = 0; r < snap.matrixRows.size() && r < 4; ++r) {
        renderMatrixRow(r, snap.matrixRows.at(r));
    }
    updateMatrixColumnWidths();
    updateMatrixTableHeight();
    renderBitfield(snap.bitfield);
}

void Ieee754ConverterWidget::updateInputFieldWidths() {
    const int maxW = (precision_ == Precision::Float32) ? kInputMaxWidthFloat32 : kInputMaxWidthFloat64;
    for (QLineEdit* edit : {floatEdit_, hexEdit_, signedEdit_, unsignedEdit_}) {
        if (edit) edit->setMaximumWidth(maxW);
    }
}

model::Precision Ieee754ConverterWidget::modelPrecision() const noexcept {
    return (precision_ == Precision::Float32) ? model::Precision::Float32 : model::Precision::Float64;
}

void Ieee754ConverterWidget::onPrecisionChanged(int id) {
    precision_ = (id == 0) ? Precision::Float32 : Precision::Float64;
    rawData_ = model::defaultRawData(modelPrecision());
    updateInputFieldWidths();
    if (signedLabel_) signedLabel_->setText(precision_ == Precision::Float32 ? tr("Signed Int32:") : tr("Signed Int64:"));
    if (unsignedLabel_) unsignedLabel_->setText(precision_ == Precision::Float32 ? tr("Unsigned UInt32:") : tr("Unsigned UInt64:"));

    clearInputValidationErrors();
    renderSnapshot(model::buildSnapshot(rawData_, modelPrecision()));
}

void Ieee754ConverterWidget::handleFieldEdited(QLineEdit* sourceEdit, model::InputField field) {
    if (isSyncing_ || !sourceEdit) return;
    isSyncing_ = true;

    const auto parsed = model::parseInput(field, sourceEdit->text(), modelPrecision());
    if (parsed.isValid) {
        rawData_ = parsed.rawData;
        clearInputValidationErrors();
        renderSnapshot(model::buildSnapshot(rawData_, modelPrecision()), sourceEdit);
    } else {
        setFieldValidationError(sourceEdit, parsed.errorMessage);
    }
    isSyncing_ = false;
}

void Ieee754ConverterWidget::onPresetClicked(double value) {
    rawData_ = model::rawFromDouble(value, modelPrecision());
    clearInputValidationErrors();
    renderSnapshot(model::buildSnapshot(rawData_, modelPrecision()));
}

void Ieee754ConverterWidget::renderSnapshot(const model::ConversionSnapshot& snapshot, QLineEdit* skipEdit) {
    isSyncing_ = true;
    if (skipEdit != floatEdit_) floatEdit_->setText(snapshot.inputs.floatText);
    if (skipEdit != hexEdit_) hexEdit_->setText(snapshot.inputs.hexText);
    if (skipEdit != signedEdit_) signedEdit_->setText(snapshot.inputs.signedText);
    if (skipEdit != unsignedEdit_) unsignedEdit_->setText(snapshot.inputs.unsignedText);

    for (int r = 0; r < snapshot.matrixRows.size() && r < 4; ++r) {
        renderMatrixRow(r, snapshot.matrixRows.at(r));
    }
    updateMatrixColumnWidths();
    updateMatrixTableHeight();
    renderBitfield(snapshot.bitfield);
    isSyncing_ = false;
}

void Ieee754ConverterWidget::renderMatrixRow(int row, const model::EndianMatrixRow& data) {
    if (!matrixTable_) return;
    const QFont fixedFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    QFont boldFont = matrixTable_->font();
    boldFont.setBold(true);

    const QString rowTip = QStringLiteral("%1\n%2: %3 | %4: %5")
        .arg(data.fullDesc, tr("Signed"), data.signedValue, tr("Unsigned"), data.unsignedValue);

    auto* item0 = new QTableWidgetItem(data.orderLabel);
    item0->setToolTip(rowTip);
    item0->setFont(boldFont);
    matrixTable_->setItem(row, 0, item0);

    const QStringList cols{data.rawHex, data.registerWords, data.floatValue, data.signedValue, data.unsignedValue};
    for (int c = 0; c < cols.size(); ++c) {
        auto* item = new QTableWidgetItem(cols.at(c));
        item->setFont(fixedFont);
        item->setToolTip(rowTip);
        matrixTable_->setItem(row, c + 1, item);
    }

    auto* actionContainer = new QWidget(matrixTable_);
    auto* actionLayout = new QHBoxLayout(actionContainer);
    actionLayout->setContentsMargins(4, 2, 4, 2);
    actionLayout->setSpacing(4);
    const QString btnStyle = common::theme_ui::neutralActionStyleSheet(palette());

    auto* copyHexBtn = new QPushButton(tr("Copy Hex"), actionContainer);
    copyHexBtn->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    copyHexBtn->setMinimumHeight(24);
    copyHexBtn->setStyleSheet(btnStyle);
    copyHexBtn->setToolTip(tr("Copy Hex formatted bytes"));
    connect(copyHexBtn, &QPushButton::clicked, this, [this, row]() { onCopyHexClicked(row); });
    actionLayout->addWidget(copyHexBtn);

    auto* copyWordsBtn = new QPushButton(tr("Copy Words"), actionContainer);
    copyWordsBtn->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    copyWordsBtn->setMinimumHeight(24);
    copyWordsBtn->setStyleSheet(btnStyle);
    copyWordsBtn->setToolTip(tr("Copy Modbus Register Words"));
    connect(copyWordsBtn, &QPushButton::clicked, this, [this, row]() { onCopyWordsClicked(row); });
    actionLayout->addWidget(copyWordsBtn);

    matrixTable_->setCellWidget(row, 6, actionContainer);
}

void Ieee754ConverterWidget::renderBitfield(const model::BitfieldProjection& bitfield) {
    if (!binaryFullLabel_ || !signBitLabel_ || !expBitsLabel_ || !fracBitsLabel_ || !formulaLabel_) return;

    const QPalette& pal = palette();
    const QString signHex = common::theme_ui::infoTextColor(pal).name(QColor::HexRgb);
    const QString expHex = common::theme_ui::successTextColor(pal).name(QColor::HexRgb);
    const QString fracHex = common::theme_ui::warningTextColor(pal).name(QColor::HexRgb);
    binaryFullLabel_->setText(QStringLiteral("<span style='color: %1;'>%2</span> "
                                             "<span style='color: %3;'>%4</span> "
                                             "<span style='color: %5;'>%6</span>")
                                  .arg(signHex, bitfield.signBits, expHex, bitfield.expBits, fracHex, bitfield.fracBits));
    signBitLabel_->setText(bitfield.signText);
    expBitsLabel_->setText(bitfield.expText);
    fracBitsLabel_->setText(bitfield.fracText);
    formulaLabel_->setText(bitfield.formulaText);
}

void Ieee754ConverterWidget::updateMatrixColumnWidths() {
    if (!matrixTable_) return;
    QHeaderView* header = matrixTable_->horizontalHeader();
    for (int c = 0; c < matrixTable_->columnCount(); ++c) {
        header->setSectionResizeMode(c, QHeaderView::ResizeToContents);
    }
    matrixTable_->setColumnHidden(4, false);
    matrixTable_->setColumnHidden(5, false);
    matrixTable_->resizeColumnsToContents();

    int allColsWidth = 0;
    for (int c = 0; c < matrixTable_->columnCount(); ++c) {
        allColsWidth += matrixTable_->columnWidth(c);
    }

    const int viewportWidth = matrixTable_->viewport()->width();
    const bool hasMeasuredViewport = (matrixTable_->isVisible() && viewportWidth > 0) || (viewportWidth > 200);
    const bool overflow = hasMeasuredViewport && (allColsWidth > viewportWidth);
    const bool hideIntCols = overflow && !userShowIntCols_;
    matrixTable_->setColumnHidden(4, hideIntCols);
    matrixTable_->setColumnHidden(5, hideIntCols);
    if (showIntColsBtn_) {
        showIntColsBtn_->setVisible(overflow);
    }

    int visibleNaturalWidth = 0;
    for (int c = 0; c < matrixTable_->columnCount(); ++c) {
        if (!matrixTable_->isColumnHidden(c)) {
            visibleNaturalWidth += matrixTable_->columnWidth(c);
        }
    }
    if (hasMeasuredViewport && viewportWidth > visibleNaturalWidth) {
        header->setSectionResizeMode(2, QHeaderView::Stretch);
        header->setSectionResizeMode(3, QHeaderView::Stretch);
    }
}

void Ieee754ConverterWidget::updateMatrixTableHeight() {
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

void Ieee754ConverterWidget::clearInputValidationErrors() {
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

void Ieee754ConverterWidget::setFieldValidationError(QLineEdit* edit, const QString& reason) {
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

void Ieee754ConverterWidget::onCopyHexClicked(int row) {
    if (!matrixTable_ || row < 0 || row >= matrixTable_->rowCount()) return;
    if (const auto* item = matrixTable_->item(row, 1)) {
        copyToClipboard(item->text(), tr("Copied Hex: %1").arg(item->text()));
    }
}

void Ieee754ConverterWidget::onCopyWordsClicked(int row) {
    if (!matrixTable_ || row < 0 || row >= matrixTable_->rowCount()) return;
    if (const auto* item = matrixTable_->item(row, 2)) {
        copyToClipboard(item->text(), tr("Copied Register Words: %1").arg(item->text()));
    }
}

void Ieee754ConverterWidget::copyToClipboard(const QString& text, const QString& successMsg) {
    if (auto* clipboard = QGuiApplication::clipboard()) {
        clipboard->setText(text);
    }
    emit copiedToClipboard(text);
    if (isVisible()) {
        QToolTip::showText(QCursor::pos(), successMsg, this, {}, 2000);
    }
}

} // namespace ui::views::converter
