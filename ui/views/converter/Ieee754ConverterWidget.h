// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include <QList>
#include <QWidget>
#include <array>
#include <cstdint>
#include "analyzer/Ieee754ConverterModel.h"

class QButtonGroup;
class QFrame;
class QGridLayout;
class QLabel;
class QLineEdit;
class QPushButton;
class QRadioButton;
class QTableWidget;
class QTableWidgetItem;
class QToolButton;
class QVBoxLayout;

namespace ui::widgets {
class CompactStackedWidget;
}

namespace ui::views::converter {

// Role: Passive View for IEEE 754 Float32/Float64 and Modbus endianness permutations.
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
    void onPresetClicked(double value);
    void onCopyHexClicked(int row);
    void onCopyWordsClicked(int row);
    void onCopyLiteralClicked();
    void onBitToggled(int bitIndex);

private:
    struct EndianCardWidgets {
        QFrame* frame = nullptr;
        QLabel* titleLabel = nullptr;
        QToolButton* copyHexBtn = nullptr;
        QToolButton* copyWordsBtn = nullptr;
        QLabel* hexLabel = nullptr;
        QLabel* wordsLabel = nullptr;
        QLabel* floatLabel = nullptr;
        QLabel* intLabel = nullptr;
    };

    void setupUi();
    QFrame* createSectionCard(const QString& objectName, QVBoxLayout* parentLayout, QVBoxLayout** innerLayoutOut);
    void setupTopControlsCard(QVBoxLayout* mainLayout);
    void setupPresetsSection(QVBoxLayout* cardLayout);
    void setupInputSection(QVBoxLayout* mainLayout);
    void setupMatrixSection(QVBoxLayout* mainLayout);
    void setupMatrixCards(QVBoxLayout* stackParent);
    void setupBitfieldSection(QVBoxLayout* mainLayout);
    void setupBitStrip(QVBoxLayout* cardLayout);
    void applyResponsiveInputGrid(bool twoColumns);
    void updateAdaptiveLayout();
    void applyThemeStyles();
    void applyBitfieldStyles();
    void updateInputFieldWidths();
    void updateMatrixColumnWidths();
    void updateMatrixTableHeight();
    void retranslateUi();

    [[nodiscard]] ::modbus::analyzer::ieee754::Precision modelPrecision() const noexcept;
    [[nodiscard]] QTableWidgetItem* ensureMatrixItem(int row, int col, const QFont& font);
    void handleFieldEdited(QLineEdit* sourceEdit, ::modbus::analyzer::ieee754::InputField field);
    void renderSnapshot(const ::modbus::analyzer::ieee754::ConversionSnapshot& snapshot,
                        QLineEdit* skipEdit = nullptr);
    void renderMatrixRow(int row, const ::modbus::analyzer::ieee754::EndianMatrixRow& data);
    void renderMatrixCard(int row, const ::modbus::analyzer::ieee754::EndianMatrixRow& data);
    void renderBitfield(const ::modbus::analyzer::ieee754::BitfieldProjection& bitfield);
    void renderBitStrip();
    void clearInputValidationErrors();
    void setFieldValidationError(QLineEdit* edit, const QString& reason);
    void copyToClipboard(const QString& text, const QString& successMsg);

    // --- State ---
    Precision precision_ = Precision::Float32;
    uint64_t rawData_ = 0x42F6E979ULL;
    bool isSyncing_ = false;
    bool twoColInputGrid_ = false;
    bool userShowIntCols_ = false;
    QLineEdit* errorField_ = nullptr;
    QString errorReason_;
    QString currentCLiteral_;
    ::modbus::analyzer::ieee754::ValueClass currentValueClass_ = ::modbus::analyzer::ieee754::ValueClass::Normal;

    // --- Cards ---
    QList<QFrame*> sectionCards_;

    // --- Precision & Presets ---
    QLabel* precisionTitleLabel_ = nullptr;
    QButtonGroup* precisionBtnGroup_ = nullptr;
    QRadioButton* radioFloat32_ = nullptr;
    QRadioButton* radioFloat64_ = nullptr;
    QLabel* presetsTitleLabel_ = nullptr;
    QWidget* presetsContainer_ = nullptr;
    QList<QPushButton*> presetButtons_;
    QPushButton* maxNormalBtn_ = nullptr;
    QPushButton* infBtn_ = nullptr;
    QPushButton* nanBtn_ = nullptr;

    // --- Reactive Input Area ---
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

    // --- Endian Matrix & Narrow Cards ---
    QLabel* matrixTitleLabel_ = nullptr;
    QPushButton* showIntColsBtn_ = nullptr;
    widgets::CompactStackedWidget* matrixViewStack_ = nullptr;
    QTableWidget* matrixTable_ = nullptr;
    QWidget* matrixCardsContainer_ = nullptr;
    std::array<QPushButton*, 4> matrixCopyHexBtns_{};
    std::array<QPushButton*, 4> matrixCopyWordsBtns_{};
    std::array<EndianCardWidgets, 4> matrixCards_{};

    // --- Bitfield Breakdown & Interactive Bit Strip ---
    QLabel* bitfieldTitleLabel_ = nullptr;
    QLabel* classBadgeLabel_ = nullptr;
    QPushButton* copyLiteralBtn_ = nullptr;
    QWidget* bitStripContainer_ = nullptr;
    std::array<QWidget*, 16> nibbleContainers_{};
    std::array<QLabel*, 16> nibbleRangeLabels_{};
    std::array<QToolButton*, 64> bitButtons_{};
    QLabel* binaryFullLabel_ = nullptr;
    QLabel* signBitLabel_ = nullptr;
    QLabel* expBitsLabel_ = nullptr;
    QLabel* fracBitsLabel_ = nullptr;
    QLabel* formulaLabel_ = nullptr;
};

} // namespace ui::views::converter
