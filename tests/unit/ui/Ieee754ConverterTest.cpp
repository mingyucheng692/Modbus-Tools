// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include <gtest/gtest.h>
#include "analyzer/FrameBuilderModel.h"
#include "common/ThemeUi.h"
#include "views/converter/Ieee754ConverterWidget.h"

#include <QApplication>
#include <QEvent>
#include <QFrame>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QResizeEvent>
#include <QSignalSpy>
#include <QStackedWidget>
#include <QTableWidget>
#include <QToolButton>
#include <limits>

namespace ui::views::converter {

class Ieee754ConverterTest : public ::testing::Test {
protected:
    void SetUp() override {
        widget_ = std::make_unique<Ieee754ConverterWidget>();
    }

    void TearDown() override {
        widget_.reset();
    }

    std::unique_ptr<Ieee754ConverterWidget> widget_;
};

TEST_F(Ieee754ConverterTest, InitialState_DefaultValuesAreValid) {
    auto* floatEdit = widget_->findChild<QLineEdit*>();
    ASSERT_NE(floatEdit, nullptr);

    auto* matrixTable = widget_->findChild<QTableWidget*>();
    ASSERT_NE(matrixTable, nullptr);
    EXPECT_EQ(matrixTable->rowCount(), 4);
    EXPECT_EQ(matrixTable->columnCount(), 7);

    // Initial default is 123.456
    auto* itemAbcdHex = matrixTable->item(0, 1);
    ASSERT_NE(itemAbcdHex, nullptr);
    EXPECT_EQ(itemAbcdHex->text(), QStringLiteral("42 F6 E9 79"));

    // Check CDAB word swap: E9 79 42 F6
    auto* itemCdabHex = matrixTable->item(1, 1);
    ASSERT_NE(itemCdabHex, nullptr);
    EXPECT_EQ(itemCdabHex->text(), QStringLiteral("E9 79 42 F6"));
}

TEST_F(Ieee754ConverterTest, FloatInput_DerivesHexAndIntegers) {
    auto lineEdits = widget_->findChildren<QLineEdit*>();
    ASSERT_GE(lineEdits.size(), 4);

    QLineEdit* floatEdit = lineEdits[0];
    QLineEdit* hexEdit = lineEdits[1];
    QLineEdit* signedEdit = lineEdits[2];
    QLineEdit* unsignedEdit = lineEdits[3];

    // Input 100.0f
    floatEdit->setText(QStringLiteral("100.0"));
    QMetaObject::invokeMethod(floatEdit, "textEdited", Q_ARG(QString, QStringLiteral("100.0")));

    EXPECT_EQ(hexEdit->text(), QStringLiteral("42 C8 00 00"));
    EXPECT_EQ(signedEdit->text(), QStringLiteral("1120403456"));
    EXPECT_EQ(unsignedEdit->text(), QStringLiteral("1120403456"));

    auto* matrixTable = widget_->findChild<QTableWidget*>();
    ASSERT_NE(matrixTable, nullptr);

    // ABCD hex is 42 C8 00 00
    EXPECT_EQ(matrixTable->item(0, 1)->text(), QStringLiteral("42 C8 00 00"));
    // CDAB hex is 00 00 42 C8
    EXPECT_EQ(matrixTable->item(1, 1)->text(), QStringLiteral("00 00 42 C8"));
    // BADC hex is C8 42 00 00
    EXPECT_EQ(matrixTable->item(2, 1)->text(), QStringLiteral("C8 42 00 00"));
    // DCBA hex is 00 00 C8 42
    EXPECT_EQ(matrixTable->item(3, 1)->text(), QStringLiteral("00 00 C8 42"));
}

TEST_F(Ieee754ConverterTest, HexInput_DerivesFloatAndIntegers) {
    auto lineEdits = widget_->findChildren<QLineEdit*>();
    ASSERT_GE(lineEdits.size(), 4);

    QLineEdit* floatEdit = lineEdits[0];
    QLineEdit* hexEdit = lineEdits[1];

    // Input -1.0f in Hex (0xBF800000)
    hexEdit->setText(QStringLiteral("BF 80 00 00"));
    QMetaObject::invokeMethod(hexEdit, "textEdited", Q_ARG(QString, QStringLiteral("BF 80 00 00")));

    EXPECT_EQ(floatEdit->text(), QStringLiteral("-1"));

    auto* matrixTable = widget_->findChild<QTableWidget*>();
    ASSERT_NE(matrixTable, nullptr);
    EXPECT_EQ(matrixTable->item(0, 1)->text(), QStringLiteral("BF 80 00 00"));
}

TEST_F(Ieee754ConverterTest, PrecisionSwitch_Float64ModeCalculatesCorrectly) {
    auto radios = widget_->findChildren<QRadioButton*>();
    ASSERT_GE(radios.size(), 2);

    QRadioButton* radioFloat64 = radios[1];
    radioFloat64->click();

    auto lineEdits = widget_->findChildren<QLineEdit*>();
    ASSERT_GE(lineEdits.size(), 4);

    QLineEdit* floatEdit = lineEdits[0];
    QLineEdit* hexEdit = lineEdits[1];

    floatEdit->setText(QStringLiteral("1.0"));
    QMetaObject::invokeMethod(floatEdit, "textEdited", Q_ARG(QString, QStringLiteral("1.0")));

    // 1.0 in IEEE 754 Double is 0x3FF0000000000000
    EXPECT_EQ(hexEdit->text(), QStringLiteral("3F F0 00 00 00 00 00 00"));

    auto* matrixTable = widget_->findChild<QTableWidget*>();
    ASSERT_NE(matrixTable, nullptr);
    EXPECT_EQ(matrixTable->item(0, 1)->text(), QStringLiteral("3F F0 00 00 00 00 00 00"));
}

TEST_F(Ieee754ConverterTest, SpecialValues_NaNAndInfinity) {
    auto lineEdits = widget_->findChildren<QLineEdit*>();
    ASSERT_GE(lineEdits.size(), 4);

    QLineEdit* floatEdit = lineEdits[0];
    QLineEdit* hexEdit = lineEdits[1];

    // Infinity
    floatEdit->setText(QStringLiteral("+inf"));
    QMetaObject::invokeMethod(floatEdit, "textEdited", Q_ARG(QString, QStringLiteral("+inf")));
    EXPECT_EQ(hexEdit->text(), QStringLiteral("7F 80 00 00"));

    // NaN
    floatEdit->setText(QStringLiteral("nan"));
    QMetaObject::invokeMethod(floatEdit, "textEdited", Q_ARG(QString, QStringLiteral("nan")));
    QString nanHex = hexEdit->text().remove(QLatin1Char(' '));
    bool ok = false;
    uint32_t nanVal = nanHex.toUInt(&ok, 16);
    EXPECT_TRUE(ok);
    EXPECT_EQ((nanVal >> 23) & 0xFF, 0xFF);
    EXPECT_NE(nanVal & 0x7FFFFF, 0);
}

TEST_F(Ieee754ConverterTest, MaxNormalIsDynamicByPrecisionAndLanguageChangePreservesEdits) {
    auto lineEdits = widget_->findChildren<QLineEdit*>();
    ASSERT_GE(lineEdits.size(), 4);
    QLineEdit* floatEdit = lineEdits[0];
    QLineEdit* hexEdit = lineEdits[1];

    auto radios = widget_->findChildren<QRadioButton*>();
    ASSERT_GE(radios.size(), 2);
    radios[1]->click(); // Float64

    QPushButton* maxNormalBtn = nullptr;
    for (auto* btn : widget_->findChildren<QPushButton*>()) {
        if (btn->text().contains(QStringLiteral("Max Normal"))) {
            maxNormalBtn = btn;
            break;
        }
    }
    ASSERT_NE(maxNormalBtn, nullptr);
    maxNormalBtn->click();
    // IEEE 754 Double Max Normal = 0x7FEFFFFFFFFFFFFF
    EXPECT_EQ(hexEdit->text(), QStringLiteral("7F EF FF FF FF FF FF FF"));

    // LanguageChange must preserve active line edit contents without resetting from rawData_.
    floatEdit->setText(QStringLiteral("not-committed-999"));
    QEvent langEvent(QEvent::LanguageChange);
    QApplication::sendEvent(widget_.get(), &langEvent);
    EXPECT_EQ(floatEdit->text(), QStringLiteral("not-committed-999"));
}

TEST_F(Ieee754ConverterTest, InvalidInputAppliesErrorBorderAndSubnormalFormulaAndCopySignalWork) {
    auto lineEdits = widget_->findChildren<QLineEdit*>();
    ASSERT_GE(lineEdits.size(), 4);
    QLineEdit* floatEdit = lineEdits[0];
    QLineEdit* hexEdit = lineEdits[1];

    floatEdit->setText(QStringLiteral("not-a-float"));
    QMetaObject::invokeMethod(floatEdit, "textEdited", Q_ARG(QString, QStringLiteral("not-a-float")));
    const QString expectedErrHex = ui::common::theme_ui::errorTextColor(floatEdit->palette()).name(QColor::HexRgb);
    EXPECT_TRUE(floatEdit->styleSheet().contains(expectedErrHex, Qt::CaseInsensitive));

    // Float32 smallest subnormal (0x00000001): formula must use 2^(-126) and (0 + ...), not (1 + ...).
    hexEdit->setText(QStringLiteral("00 00 00 01"));
    QMetaObject::invokeMethod(hexEdit, "textEdited", Q_ARG(QString, QStringLiteral("00 00 00 01")));
    EXPECT_TRUE(floatEdit->styleSheet().isEmpty());

    bool foundSubnormalFormula = false;
    for (auto* label : widget_->findChildren<QLabel*>()) {
        if (label->text().contains(QStringLiteral("2^(-126)")) && label->text().contains(QStringLiteral("(0 + 0x1/2^23)"))) {
            foundSubnormalFormula = true;
            break;
        }
    }
    EXPECT_TRUE(foundSubnormalFormula);

    QSignalSpy copiedSpy(widget_.get(), &Ieee754ConverterWidget::copiedToClipboard);
    QPushButton* copyHexBtn = nullptr;
    for (auto* btn : widget_->findChildren<QPushButton*>()) {
        if (btn->text().contains(QStringLiteral("Hex"))) {
            copyHexBtn = btn;
            break;
        }
    }
    ASSERT_NE(copyHexBtn, nullptr);
    copyHexBtn->click();
    EXPECT_EQ(copiedSpy.count(), 1);
}

TEST_F(Ieee754ConverterTest, ResponsiveLayout_NarrowAndWideWrapButtonsWithoutStretching) {
    widget_->show();
    for (const QSize size : {QSize(560, 480), QSize(1440, 900)}) {
        const QSize oldSize = widget_->size();
        widget_->resize(size);
        QResizeEvent resizeEvt(size, oldSize);
        QApplication::sendEvent(widget_.get(), &resizeEvt);
        if (widget_->layout()) widget_->layout()->activate();

        auto* presetsBox = widget_->findChild<QWidget*>(QStringLiteral("ieeePresetsContainer"));
        ASSERT_NE(presetsBox, nullptr);
        if (presetsBox->layout()) presetsBox->layout()->activate();
        for (auto* btn : presetsBox->findChildren<QPushButton*>()) {
            const QRect bounds(btn->mapTo(widget_.get(), QPoint(0, 0)), btn->size());
            EXPECT_GE(bounds.left(), 0);
            EXPECT_LE(bounds.right(), widget_->width());
            EXPECT_LE(btn->width(), btn->sizeHint().width() + 8);
        }
        for (auto* edit : widget_->findChildren<QLineEdit*>()) {
            const QRect bounds(edit->mapTo(widget_.get(), QPoint(0, 0)), edit->size());
            EXPECT_GE(bounds.left(), 0);
            EXPECT_LE(bounds.right(), widget_->width());
        }
    }
    widget_->close();
}

TEST_F(Ieee754ConverterTest, InputWidthsCappedAndLabelsStayTightAtWideAndNarrow) {
    widget_->show();
    for (const QSize size : {QSize(540, 600), QSize(1440, 900)}) {
        const QSize oldSize = widget_->size();
        widget_->resize(size);
        QResizeEvent resizeEvt(size, oldSize);
        QApplication::sendEvent(widget_.get(), &resizeEvt);
        if (widget_->layout()) widget_->layout()->activate();

        for (auto* edit : widget_->findChildren<QLineEdit*>()) {
            EXPECT_LE(edit->width(), 220);
        }
        QLabel* widestLabel = nullptr;
        for (auto* lbl : widget_->findChildren<QLabel*>()) {
            if (lbl->text() == QStringLiteral("Unsigned UInt32:")) {
                widestLabel = lbl;
                break;
            }
        }
        ASSERT_NE(widestLabel, nullptr);
        auto edits = widget_->findChildren<QLineEdit*>();
        ASSERT_GE(edits.size(), 4);
        const int labelRight = widestLabel->mapTo(widget_.get(), QPoint(widestLabel->width(), 0)).x();
        const int editLeft = edits.at(3)->mapTo(widget_.get(), QPoint(0, 0)).x();
        EXPECT_LE(editLeft - labelRight, 16);
    }

    auto radios = widget_->findChildren<QRadioButton*>();
    ASSERT_GE(radios.size(), 2);
    radios[1]->click(); // Float64
    if (widget_->layout()) widget_->layout()->activate();
    for (auto* edit : widget_->findChildren<QLineEdit*>()) {
        EXPECT_LE(edit->width(), 270);
    }
    widget_->close();
}

TEST_F(Ieee754ConverterTest, MatrixAutoFoldsIntColumnsWhenNarrowAndRestoresWhenWide) {
    widget_->show();
    auto* matrixTable = widget_->findChild<QTableWidget*>();
    auto* showIntColsBtn = widget_->findChild<QPushButton*>(QStringLiteral("ieeeShowIntColsBtn"));
    ASSERT_NE(matrixTable, nullptr);
    ASSERT_NE(showIntColsBtn, nullptr);

    // A fixed 700px "narrow" anchor is font-dependent: with wider platform
    // fonts the five core columns alone exceed it and the widget correctly
    // switches to the scrolling card view instead of folding. Derive a
    // font-independent fold window instead: switch to the expanded state
    // from a narrow width (the user branch keeps pure ResizeToContents
    // widths — the fit branch would stretch columns 2/3 and pollute the
    // measurement), then pick the midpoint between the core-only width and
    // the all-columns width. Folding then holds with a large margin on both
    // sides.
    widget_->resize(300, 560);
    QCoreApplication::processEvents();
    if (widget_->layout()) widget_->layout()->activate();
    showIntColsBtn->click();  // expanded state -> column widths = content widths

    int allColsWidth = 0;
    int coreColsWidth = 0;
    for (int c = 0; c < matrixTable->columnCount(); ++c) {
        const int w = matrixTable->columnWidth(c);
        allColsWidth += w;
        if (c != 4 && c != 5) coreColsWidth += w;
    }
    ASSERT_GT(allColsWidth, coreColsWidth + 40);
    const int foldWidth =
        (coreColsWidth + allColsWidth) / 2 + matrixTable->frameWidth() * 2 + 20;

    showIntColsBtn->click();  // restore automatic behaviour at the fold width
    widget_->resize(foldWidth, 560);
    QCoreApplication::processEvents();
    if (widget_->layout()) widget_->layout()->activate();

    EXPECT_TRUE(matrixTable->isColumnHidden(4));
    EXPECT_TRUE(matrixTable->isColumnHidden(5));
    EXPECT_FALSE(showIntColsBtn->isHidden());

    showIntColsBtn->click();
    EXPECT_FALSE(matrixTable->isColumnHidden(4));
    EXPECT_FALSE(matrixTable->isColumnHidden(5));

    showIntColsBtn->click();
    EXPECT_TRUE(matrixTable->isColumnHidden(4));
    EXPECT_TRUE(matrixTable->isColumnHidden(5));

    const QSize wideSize(1440, 900);
    widget_->resize(wideSize);
    QResizeEvent wideEvt(wideSize, QSize(foldWidth, 560));
    QApplication::sendEvent(widget_.get(), &wideEvt);
    if (widget_->layout()) widget_->layout()->activate();

    EXPECT_FALSE(matrixTable->isColumnHidden(4));
    EXPECT_FALSE(matrixTable->isColumnHidden(5));
    EXPECT_TRUE(showIntColsBtn->isHidden());
    widget_->close();
}

TEST_F(Ieee754ConverterTest, CopyWordsFeedsFrameBuilderAndInteractiveBitFlipWorks) {
    QSignalSpy copiedSpy(widget_.get(), &Ieee754ConverterWidget::copiedToClipboard);
    QPushButton* cdabWordsBtn = nullptr;
    int wordsBtnCount = 0;
    for (auto* btn : widget_->findChildren<QPushButton*>()) {
        if (btn->text() == QStringLiteral("Copy Words")) {
            if (wordsBtnCount == 1) {
                cdabWordsBtn = btn;
                break;
            }
            ++wordsBtnCount;
        }
    }
    ASSERT_NE(cdabWordsBtn, nullptr);
    cdabWordsBtn->click();
    ASSERT_EQ(copiedSpy.count(), 1);
    const QString copiedWords = copiedSpy.takeFirst().at(0).toString();
    EXPECT_EQ(copiedWords, QStringLiteral("E979 42F6"));

    ::modbus::analyzer::frame_builder::FrameBuildRequest req;
    req.protocol = ::modbus::analyzer::frame_builder::FrameProtocol::Rtu;
    req.slaveIdText = QStringLiteral("1");
    req.functionCode = ::modbus::base::FunctionCode::WriteMultipleRegisters;
    req.startAddressText = QStringLiteral("0");
    req.quantity = 2;
    req.dataFormatIndex = 0;
    req.writeDataText = copiedWords;
    const auto built = ::modbus::analyzer::frame_builder::buildFrame(req);
    EXPECT_TRUE(built.isValid);

    auto* signBitBtn = widget_->findChild<QToolButton*>(QStringLiteral("ieeeBitBtn31"));
    ASSERT_NE(signBitBtn, nullptr);
    EXPECT_EQ(signBitBtn->text(), QStringLiteral("0"));
    signBitBtn->click();
    EXPECT_EQ(signBitBtn->text(), QStringLiteral("1"));
    auto edits = widget_->findChildren<QLineEdit*>();
    ASSERT_GE(edits.size(), 1);
    EXPECT_EQ(edits.first()->text(), QStringLiteral("-123.456"));

    auto* copyLiteralBtn = widget_->findChild<QPushButton*>(QStringLiteral("ieeeCopyLiteralBtn"));
    ASSERT_NE(copyLiteralBtn, nullptr);
    copyLiteralBtn->click();
    ASSERT_EQ(copiedSpy.count(), 1);
    EXPECT_EQ(copiedSpy.takeFirst().at(0).toString(), QStringLiteral("-123.456f"));
}

TEST_F(Ieee754ConverterTest, ExtremelyNarrowWidthSwitchesMatrixToCardViewAndRestoresTable) {
    widget_->show();
    auto* stack = widget_->findChild<QStackedWidget*>(QStringLiteral("ieeeMatrixStack"));
    ASSERT_NE(stack, nullptr);

    const QSize veryNarrow(420, 640);
    widget_->resize(veryNarrow);
    QResizeEvent narrowEvt(veryNarrow, QSize(1440, 900));
    QApplication::sendEvent(widget_.get(), &narrowEvt);
    if (widget_->layout()) widget_->layout()->activate();
    EXPECT_EQ(stack->currentIndex(), 1);

    const QSize wide(1440, 900);
    widget_->resize(wide);
    QResizeEvent wideEvt(wide, veryNarrow);
    QApplication::sendEvent(widget_.get(), &wideEvt);
    if (widget_->layout()) widget_->layout()->activate();
    EXPECT_EQ(stack->currentIndex(), 0);
    widget_->close();
}

TEST_F(Ieee754ConverterTest, Float64CopyWordsFeedsFrameBuilderAndToggles64BitStrip) {
    widget_->show();
    auto radios = widget_->findChildren<QRadioButton*>();
    ASSERT_GE(radios.size(), 2);
    auto* bit63 = widget_->findChild<QToolButton*>(QStringLiteral("ieeeBitBtn63"));
    ASSERT_NE(bit63, nullptr);
    EXPECT_FALSE(bit63->isVisible());

    radios[1]->click(); // Float64
    EXPECT_TRUE(bit63->isVisible());

    QSignalSpy copiedSpy(widget_.get(), &Ieee754ConverterWidget::copiedToClipboard);
    QPushButton* abcdWordsBtn = nullptr;
    for (auto* btn : widget_->findChildren<QPushButton*>()) {
        if (btn->text() == QStringLiteral("Copy Words")) {
            abcdWordsBtn = btn;
            break;
        }
    }
    ASSERT_NE(abcdWordsBtn, nullptr);
    abcdWordsBtn->click();
    ASSERT_EQ(copiedSpy.count(), 1);
    const QString copiedWords64 = copiedSpy.takeFirst().at(0).toString();

    ::modbus::analyzer::frame_builder::FrameBuildRequest req;
    req.protocol = ::modbus::analyzer::frame_builder::FrameProtocol::Rtu;
    req.slaveIdText = QStringLiteral("1");
    req.functionCode = ::modbus::base::FunctionCode::WriteMultipleRegisters;
    req.startAddressText = QStringLiteral("0");
    req.quantity = 4;
    req.dataFormatIndex = 0;
    req.writeDataText = copiedWords64;
    EXPECT_TRUE(::modbus::analyzer::frame_builder::buildFrame(req).isValid);

    bit63->click();
    auto edits = widget_->findChildren<QLineEdit*>();
    ASSERT_GE(edits.size(), 1);
    EXPECT_TRUE(edits.first()->text().startsWith(QLatin1Char('-')));

    radios[0]->click(); // Back to Float32
    EXPECT_FALSE(bit63->isVisible());
    widget_->close();
}

TEST_F(Ieee754ConverterTest, ThemePaletteChangeUpdatesCardStyles) {
    auto* inputCard = widget_->findChild<QFrame*>(QStringLiteral("ieeeInputCard"));
    ASSERT_NE(inputCard, nullptr);

    QPalette lightPal;
    lightPal.setColor(QPalette::Window, QColor(245, 245, 245));
    lightPal.setColor(QPalette::Base, QColor(255, 255, 255));
    widget_->setPalette(lightPal);
    QEvent lightEvt(QEvent::PaletteChange);
    QApplication::sendEvent(widget_.get(), &lightEvt);
    const QString lightCss = inputCard->styleSheet();

    QPalette darkPal;
    darkPal.setColor(QPalette::Window, QColor(28, 30, 34));
    darkPal.setColor(QPalette::Base, QColor(36, 39, 44));
    widget_->setPalette(darkPal);
    QEvent darkEvt(QEvent::PaletteChange);
    QApplication::sendEvent(widget_.get(), &darkEvt);
    const QString darkCss = inputCard->styleSheet();

    EXPECT_FALSE(lightCss.isEmpty());
    EXPECT_FALSE(darkCss.isEmpty());
    EXPECT_NE(lightCss, darkCss);
}

} // namespace ui::views::converter
