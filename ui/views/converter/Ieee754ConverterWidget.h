// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include <QList>
#include <QWidget>
#include <cstdint>
#include "analyzer/AnalyzerCommon.h"
#include "modbus/base/ModbusTypes.h"

class QButtonGroup;
class QGridLayout;
class QLabel;
class QLineEdit;
class QPushButton;
class QRadioButton;
class QTableWidget;

namespace ui::views::converter {

// Role: Interactive conversion workspace for IEEE 754 Float32/Float64 and Modbus endianness permutations.
// Thread-safety: Single-threaded (bound to GUI thread).
// Ownership: Owned by QObject parent hierarchy.
class Ieee754ConverterWidget : public QWidget {
    Q_OBJECT

public:
    enum class Precision {
        Float32,
        Float64
    };

    explicit Ieee754ConverterWidget(QWidget* parent = nullptr);
    ~Ieee754ConverterWidget() override = default;

signals:
    void copiedToClipboard(const QString& text);

protected:
    void changeEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private slots:
    void onPrecisionChanged(int id);
    void onFloatInputEdited();
    void onHexInputEdited();
    void onSignedIntInputEdited();
    void onUnsignedIntInputEdited();
    void onPresetClicked(double value, bool isSpecial = false, uint64_t specialRaw = 0);
    void onCopyHexClicked(int row);
    void onCopyWordsClicked(int row);

private:
    void setupUi();
    void setupPrecisionSection(class QVBoxLayout* mainLayout);
    void setupPresetsSection(class QVBoxLayout* mainLayout);
    void setupInputSection(class QVBoxLayout* mainLayout);
    void setupMatrixSection(class QVBoxLayout* mainLayout);
    void setupBitfieldSection(class QVBoxLayout* mainLayout);
    void applyResponsiveInputGrid(bool twoColumns);
    void updateAdaptiveLayout();
    void applyThemeStyles();
    void updateMatrixColumnWidths();
    void updateMatrixTableHeight();
    void retranslateUi();
    void updateAllViewsFromRaw();
    void updateInputFields();
    void updateMatrixTable();
    void updateBitfieldBreakdown();
    void updateFloat32Bitfield();
    void updateFloat64Bitfield();
    void clearInputValidationErrors();
    void setFieldValidationError(QLineEdit* edit, const QString& reason);
    void copyToClipboard(const QString& text, const QString& successMsg);

    [[nodiscard]] QString formatBinaryWithSpaces(uint64_t val, int bitCount) const;
    [[nodiscard]] QString rawHexFormatted(const uint8_t* bytes, int count) const;

    // --- State ---
    Precision precision_ = Precision::Float32;
    uint64_t rawData_ = 0x42F6E979; ///< Default to 123.456f in Big-Endian
    bool isSyncing_ = false;
    bool twoColInputGrid_ = false;
    QLineEdit* errorField_ = nullptr;
    QString errorReason_;

    // --- UI Controls ---
    QLabel* precisionTitleLabel_ = nullptr;
    QButtonGroup* precisionBtnGroup_ = nullptr;
    QRadioButton* radioFloat32_ = nullptr;
    QRadioButton* radioFloat64_ = nullptr;

    // Quick Presets
    QLabel* presetsTitleLabel_ = nullptr;
    QWidget* presetsContainer_ = nullptr;
    QList<QPushButton*> presetButtons_;
    QPushButton* maxNormalBtn_ = nullptr;
    QPushButton* infBtn_ = nullptr;
    QPushButton* nanBtn_ = nullptr;

    // Reactive Input Area
    QLabel* inputTitleLabel_ = nullptr;
    QGridLayout* inputGridLayout_ = nullptr;
    QLabel* floatLabel_ = nullptr;
    QLineEdit* floatEdit_ = nullptr;
    QLabel* hexLabel_ = nullptr;
    QLineEdit* hexEdit_ = nullptr;
    QLabel* signedLabel_ = nullptr;
    QLineEdit* signedEdit_ = nullptr;
    QLabel* unsignedLabel_ = nullptr;
    QLineEdit* unsignedEdit_ = nullptr;
    QLabel* inputHintLabel_ = nullptr;

    // Endian Matrix Table
    QLabel* matrixTitleLabel_ = nullptr;
    QTableWidget* matrixTable_ = nullptr;

    // Bitfield Breakdown
    QLabel* bitfieldTitleLabel_ = nullptr;
    QLabel* binaryFullLabel_ = nullptr;
    QLabel* signBitLabel_ = nullptr;
    QLabel* expBitsLabel_ = nullptr;
    QLabel* fracBitsLabel_ = nullptr;
    QLabel* formulaLabel_ = nullptr;
};

} // namespace ui::views::converter
