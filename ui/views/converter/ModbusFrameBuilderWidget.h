// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include <QString>
#include <QWidget>
#include "analyzer/FrameBuilderModel.h"

class QComboBox;
class QGridLayout;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QTableWidget;
class QVBoxLayout;

namespace infra::config {
class ISettingsService;
}

namespace ui::application::tools {
class FrameBuilderPresenter;
}

namespace ui::views::converter {

// Role: Passive View for visual building of raw Modbus RTU, TCP, and ASCII frames.
// Thread-safety: Single-threaded (bound to GUI thread).
// Ownership: Owned by QObject parent hierarchy; owns FrameBuilderPresenter.
class ModbusFrameBuilderWidget : public QWidget {
    Q_OBJECT

public:
    explicit ModbusFrameBuilderWidget(infra::config::ISettingsService* settingsService, QWidget* parent = nullptr);
    ~ModbusFrameBuilderWidget() override = default;

    void updateAddressBase(::modbus::address::AddressBase base);

signals:
    void inspectInAnalyzerRequested(const QString& hexText);
    void frameCopied(const QString& text);
    void addressBaseChanged(::modbus::address::AddressBase base);

protected:
    void changeEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private slots:
    void onProtocolChanged(int index);
    void onFunctionCodeChanged(int index);
    void onAddressBaseComboChanged(int index);
    void onParameterChanged();
    void onFrameBuilt(const ::modbus::analyzer::frame_builder::FrameBuildOutput& output);
    void onCopySpacedHexClicked();
    void onCopyCompactHexClicked();
    void onCopyCArrayClicked();
    void onInspectInAnalyzerClicked();

private:
    void setupUi();
    void setupParameterSection(QVBoxLayout* mainLayout);
    void setupOutputSection(QVBoxLayout* mainLayout);
    void setupActionsBar(QVBoxLayout* mainLayout);
    void assignControlObjectNames();
    void connectSignals();
    void applyResponsiveParamGrid(bool twoColumns);
    void applyResponsiveActionsBar(bool compactActions);
    void updateAdaptiveLayout();
    void applyThemeStyles();
    void retranslateUi();
    void applySettingsFromPresenter();
    void updateFormVisibility();
    void updateAddressBaseHints();
    void setActionButtonsEnabled(bool enabled);
    void renderFieldRows(const QVector<::modbus::analyzer::frame_builder::FrameFieldRow>& rows);
    void copyToClipboard(const QString& text, const QString& message);

    [[nodiscard]] ::modbus::analyzer::frame_builder::FrameBuildRequest buildRequest() const;

    application::tools::FrameBuilderPresenter* presenter_ = nullptr;

    // --- State ---
    bool isSyncing_ = false;
    bool twoColParamGrid_ = false;
    bool compactActionsBar_ = false;
    ::modbus::address::AddressBase currentAddressBase_ = ::modbus::address::AddressBase::Offset0Based;

    // --- UI Controls ---
    QLabel* paramTitleLabel_ = nullptr;
    QGridLayout* paramGridLayout_ = nullptr;
    QLabel* protocolLabel_ = nullptr;
    QComboBox* protocolCombo_ = nullptr;
    QLabel* slaveIdLabel_ = nullptr;
    QLineEdit* slaveIdEdit_ = nullptr;
    QLabel* functionLabel_ = nullptr;
    QComboBox* functionCombo_ = nullptr;
    QLabel* addressBaseLabel_ = nullptr;
    QComboBox* addressBaseCombo_ = nullptr;
    QLabel* addressLabel_ = nullptr;
    QLineEdit* addressEdit_ = nullptr;
    QLabel* quantityLabel_ = nullptr;
    QSpinBox* quantitySpin_ = nullptr;
    QLabel* writeDataLabel_ = nullptr;
    QLineEdit* writeDataEdit_ = nullptr;
    QLabel* dataFormatLabel_ = nullptr;
    QComboBox* dataFormatCombo_ = nullptr;

    QLabel* outputTitleLabel_ = nullptr;
    QLabel* hexOutputLabel_ = nullptr;
    QLineEdit* hexOutputEdit_ = nullptr;
    QLabel* errorLabel_ = nullptr;
    QTableWidget* breakdownTable_ = nullptr;
    QGridLayout* actionsGridLayout_ = nullptr;
    QWidget* copyButtonsContainer_ = nullptr;
    QPushButton* copySpacedBtn_ = nullptr;
    QPushButton* copyCompactBtn_ = nullptr;
    QPushButton* copyCArrayBtn_ = nullptr;
    QPushButton* inspectAnalyzerBtn_ = nullptr;
};

} // namespace ui::views::converter
