// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "views/settings/SettingsSectionWidgets.h"

#include "common/ThemeUi.h"

#include <QEnterEvent>
#include <QEvent>
#include <QFont>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPaintEvent>
#include <QRectF>
#include <QVBoxLayout>

namespace ui::views::settings {

namespace {

constexpr int kSwitchWidth = 42;
constexpr int kSwitchHeight = 24;
constexpr int kSwitchKnobMargin = 3;
constexpr int kLeadingIconSize = 18;
constexpr int kTrailingIconSize = 16;
constexpr int kBadgeDotSize = 8;

QColor switchTrackOffColor(const QPalette& palette) noexcept {
    return common::theme_ui::isDarkPalette(palette) ? QColor(0x3B, 0x42, 0x4C) : QColor(0xCF, 0xD5, 0xDC);
}

} // namespace

QLabel* createSettingsSectionHeader(const QString& text, QWidget* parent) {
    auto* label = new QLabel(text, parent);
    label->setObjectName(QStringLiteral("settingsSectionHeaderLabel"));
    QFont headerFont = label->font();
    headerFont.setWeight(QFont::DemiBold);
    label->setFont(headerFont);
    label->setContentsMargins(4, 4, 4, 0);
    return label;
}

SettingsSwitch::SettingsSwitch(QWidget* parent)
    : QAbstractButton(parent) {
    setCheckable(true);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::StrongFocus);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}

QSize SettingsSwitch::sizeHint() const {
    return {kSwitchWidth, kSwitchHeight};
}

QSize SettingsSwitch::minimumSizeHint() const {
    return sizeHint();
}

void SettingsSwitch::paintEvent(QPaintEvent* event) {
    Q_UNUSED(event);

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QPalette pal = palette();
    const bool enabled = isEnabled();
    const bool checked = isChecked();
    const QRectF trackRect(1.0, 1.0, static_cast<qreal>(width()) - 2.0, static_cast<qreal>(height()) - 2.0);
    const qreal radius = trackRect.height() / 2.0;

    QColor trackColor = checked ? common::theme_ui::infoTextColor(pal) : switchTrackOffColor(pal);
    if (!enabled) {
        trackColor.setAlpha(110);
    }

    painter.setBrush(trackColor);
    if (checked) {
        painter.setPen(Qt::NoPen);
    } else {
        QColor border = common::theme_ui::subtleBorderColor(pal);
        if (!enabled) {
            border.setAlpha(110);
        }
        painter.setPen(QPen(border, 1.0));
    }
    painter.drawRoundedRect(trackRect, radius, radius);

    if (hasFocus()) {
        QColor focusColor = common::theme_ui::infoTextColor(pal);
        focusColor.setAlpha(180);
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(focusColor, 1.5));
        painter.drawRoundedRect(trackRect.adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
    }

    const qreal knobDiameter = static_cast<qreal>(height() - 2 * kSwitchKnobMargin);
    const qreal knobX = checked
        ? static_cast<qreal>(width() - kSwitchKnobMargin) - knobDiameter
        : static_cast<qreal>(kSwitchKnobMargin);
    QColor knobColor = QColor(0xFF, 0xFF, 0xFF);
    if (!enabled) {
        knobColor.setAlpha(200);
    }
    painter.setPen(Qt::NoPen);
    painter.setBrush(knobColor);
    painter.drawEllipse(QRectF(knobX, static_cast<qreal>(kSwitchKnobMargin), knobDiameter, knobDiameter));
}

void SettingsSwitch::changeEvent(QEvent* event) {
    const auto type = event->type();
    if (type == QEvent::EnabledChange) {
        setCursor(isEnabled() ? Qt::PointingHandCursor : Qt::ArrowCursor);
        update();
    } else if (type == QEvent::PaletteChange) {
        update();
    }
    QAbstractButton::changeEvent(event);
}

SettingsItemRow::SettingsItemRow(QWidget* parent)
    : QFrame(parent) {
    setupUi();
    applyTheme();
}

void SettingsItemRow::setupUi() {
    setFrameShape(QFrame::NoFrame);
    setMinimumHeight(44);
    setAttribute(Qt::WA_Hover, true);

    rootLayout_ = new QHBoxLayout(this);
    rootLayout_->setContentsMargins(14, 10, 14, 10);
    rootLayout_->setSpacing(12);

    iconLabel_ = new QLabel(this);
    iconLabel_->setObjectName(QStringLiteral("settingsRowIconLabel"));
    iconLabel_->setFixedSize(kLeadingIconSize, kLeadingIconSize);
    iconLabel_->setVisible(false);
    rootLayout_->addWidget(iconLabel_, 0, Qt::AlignVCenter);

    auto* textColumn = new QVBoxLayout();
    textColumn->setContentsMargins(0, 0, 0, 0);
    textColumn->setSpacing(2);

    titleLabel_ = new QLabel(this);
    titleLabel_->setObjectName(QStringLiteral("settingsRowTitleLabel"));
    titleLabel_->setWordWrap(false);
    textColumn->addWidget(titleLabel_);

    subtitleLabel_ = new QLabel(this);
    subtitleLabel_->setObjectName(QStringLiteral("settingsRowSubtitleLabel"));
    subtitleLabel_->setWordWrap(true);
    subtitleLabel_->setVisible(false);
    QFont subFont = subtitleLabel_->font();
    subFont.setPointSizeF(qMax(9.0, subFont.pointSizeF() - 1.0));
    subtitleLabel_->setFont(subFont);
    textColumn->addWidget(subtitleLabel_);
    rootLayout_->addLayout(textColumn, 1);

    badgeDot_ = new QWidget(this);
    badgeDot_->setObjectName(QStringLiteral("settingsRowBadgeDot"));
    badgeDot_->setFixedSize(kBadgeDotSize, kBadgeDotSize);
    badgeDot_->setVisible(false);
    rootLayout_->addWidget(badgeDot_, 0, Qt::AlignVCenter);

    summaryLabel_ = new QLabel(this);
    summaryLabel_->setObjectName(QStringLiteral("settingsRowSummaryLabel"));
    summaryLabel_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    summaryLabel_->setVisible(false);
    rootLayout_->addWidget(summaryLabel_, 0, Qt::AlignVCenter);

    trailingInsertIndex_ = rootLayout_->count();

    trailingIconLabel_ = new QLabel(this);
    trailingIconLabel_->setObjectName(QStringLiteral("settingsRowTrailingIconLabel"));
    trailingIconLabel_->setFixedSize(kTrailingIconSize, kTrailingIconSize);
    trailingIconLabel_->setVisible(false);
    rootLayout_->addWidget(trailingIconLabel_, 0, Qt::AlignVCenter);
}

void SettingsItemRow::setIcon(std::optional<common::AppIcon> icon) {
    leadingIcon_ = icon;
    iconLabel_->setVisible(icon.has_value());
    updateIcons();
}

void SettingsItemRow::setTitle(const QString& title) {
    titleLabel_->setText(title);
}

void SettingsItemRow::setSubtitle(const QString& subtitle) {
    subtitleLabel_->setText(subtitle);
    subtitleLabel_->setVisible(!subtitle.isEmpty());
}

void SettingsItemRow::setSummaryText(const QString& summary) {
    summaryLabel_->setText(summary);
    summaryLabel_->setVisible(!summary.isEmpty());
}

void SettingsItemRow::setBadgeVisible(bool visible) {
    badgeVisible_ = visible;
    badgeDot_->setVisible(visible);
}

void SettingsItemRow::setTrailingIcon(std::optional<common::AppIcon> icon) {
    trailingIcon_ = icon;
    trailingIconLabel_->setVisible(icon.has_value());
    updateIcons();
}

void SettingsItemRow::setRightWidget(QWidget* widget) {
    if (rightWidget_ == widget) {
        return;
    }
    if (rightWidget_) {
        rootLayout_->removeWidget(rightWidget_);
        rightWidget_->deleteLater();
        rightWidget_ = nullptr;
    }
    if (widget) {
        widget->setParent(this);
        rootLayout_->insertWidget(trailingInsertIndex_, widget, 0, Qt::AlignVCenter);
        rightWidget_ = widget;
    }
}

void SettingsItemRow::setClickable(bool clickable) {
    clickable_ = clickable;
    setFocusPolicy(clickable ? Qt::StrongFocus : Qt::NoFocus);
    setCursor((clickable && isEnabled()) ? Qt::PointingHandCursor : Qt::ArrowCursor);
    if (!clickable) {
        hovered_ = false;
        pressed_ = false;
        update();
    }
}

void SettingsItemRow::paintEvent(QPaintEvent* event) {
    QFrame::paintEvent(event);
    if (!clickable_ || !isEnabled() || (!hovered_ && !pressed_)) {
        return;
    }
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    QColor overlay = common::theme_ui::rowHoverColor(palette());
    if (pressed_) {
        overlay.setAlpha(qMin(255, overlay.alpha() + 14));
    }
    painter.setPen(Qt::NoPen);
    painter.setBrush(overlay);
    painter.drawRoundedRect(rect().adjusted(2, 2, -2, -2), 4, 4);
}

void SettingsItemRow::enterEvent(QEnterEvent* event) {
    if (clickable_ && isEnabled()) {
        hovered_ = true;
        update();
    }
    QFrame::enterEvent(event);
}

void SettingsItemRow::leaveEvent(QEvent* event) {
    if (hovered_ || pressed_) {
        hovered_ = false;
        pressed_ = false;
        update();
    }
    QFrame::leaveEvent(event);
}

void SettingsItemRow::mousePressEvent(QMouseEvent* event) {
    if (clickable_ && isEnabled() && event->button() == Qt::LeftButton) {
        pressed_ = true;
        update();
        event->accept();
        return;
    }
    QFrame::mousePressEvent(event);
}

void SettingsItemRow::mouseReleaseEvent(QMouseEvent* event) {
    if (clickable_ && pressed_ && event->button() == Qt::LeftButton) {
        const bool inside = rect().contains(event->position().toPoint());
        pressed_ = false;
        update();
        if (inside && isEnabled()) {
            emit clicked();
        }
        event->accept();
        return;
    }
    QFrame::mouseReleaseEvent(event);
}

void SettingsItemRow::keyPressEvent(QKeyEvent* event) {
    if (clickable_ && isEnabled() &&
        (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter || event->key() == Qt::Key_Space)) {
        emit clicked();
        event->accept();
        return;
    }
    QFrame::keyPressEvent(event);
}

void SettingsItemRow::changeEvent(QEvent* event) {
    const auto type = event->type();
    if (type == QEvent::PaletteChange || type == QEvent::EnabledChange) {
        if (type == QEvent::EnabledChange) {
            setCursor((clickable_ && isEnabled()) ? Qt::PointingHandCursor : Qt::ArrowCursor);
        }
        applyTheme();
    }
    QFrame::changeEvent(event);
}

void SettingsItemRow::applyTheme() {
    const QPalette pal = palette();
    const QColor muted = common::theme_ui::mutedTextColor(pal);
    const QString mutedCss = common::theme_ui::colorTextStyleSheet(muted);
    subtitleLabel_->setStyleSheet(mutedCss);
    summaryLabel_->setStyleSheet(mutedCss);

    const QColor badgeColor = common::theme_ui::errorTextColor(pal);
    badgeDot_->setStyleSheet(QStringLiteral(
        "QWidget#settingsRowBadgeDot { background-color: %1; border-radius: %2px; }")
        .arg(badgeColor.name(QColor::HexRgb))
        .arg(kBadgeDotSize / 2));

    updateIcons();
}

void SettingsItemRow::updateIcons() {
    const QPalette pal = palette();
    const QColor iconColor = isEnabled()
        ? pal.color(QPalette::WindowText)
        : common::theme_ui::mutedTextColor(pal);

    if (leadingIcon_.has_value()) {
        const QIcon icon = common::loadIcon(*leadingIcon_, iconColor, kLeadingIconSize);
        iconLabel_->setPixmap(icon.pixmap(kLeadingIconSize, kLeadingIconSize));
    }
    if (trailingIcon_.has_value()) {
        const QColor trailingColor = (*trailingIcon_ == common::AppIcon::Check)
            ? common::theme_ui::infoTextColor(pal)
            : common::theme_ui::mutedTextColor(pal);
        const QIcon icon = common::loadIcon(*trailingIcon_, trailingColor, kTrailingIconSize);
        trailingIconLabel_->setPixmap(icon.pixmap(kTrailingIconSize, kTrailingIconSize));
    }
}

SettingsGroupCard::SettingsGroupCard(QWidget* parent)
    : QFrame(parent) {
    setObjectName(QStringLiteral("settingsGroupCard"));
    setFrameShape(QFrame::NoFrame);

    layout_ = new QVBoxLayout(this);
    layout_->setContentsMargins(1, 3, 1, 3);
    layout_->setSpacing(0);
    applyTheme();
}

void SettingsGroupCard::addRowWidget(QWidget* widget) {
    if (!widget) {
        return;
    }
    if (rowCount_ > 0) {
        auto* divider = new QFrame(this);
        divider->setObjectName(QStringLiteral("settingsGroupDivider"));
        divider->setFrameShape(QFrame::HLine);
        divider->setFrameShadow(QFrame::Plain);
        divider->setFixedHeight(1);
        styleDivider(divider);
        layout_->addWidget(divider);
        dividers_.push_back(divider);
    }
    widget->setParent(this);
    layout_->addWidget(widget);
    ++rowCount_;
}

void SettingsGroupCard::paintEvent(QPaintEvent* event) {
    Q_UNUSED(event);

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const QPalette pal = palette();
    const bool dark = common::theme_ui::isDarkPalette(pal);
    const QColor win = pal.color(QPalette::Window);
    const QColor cardBg = dark ? win.lighter(110) : pal.color(QPalette::Base);
    const QColor border = common::theme_ui::subtleBorderColor(pal);
    const QRectF bounds(0.5, 0.5, static_cast<qreal>(width()) - 1.0, static_cast<qreal>(height()) - 1.0);
    painter.setBrush(cardBg);
    painter.setPen(QPen(border, 1.0));
    painter.drawRoundedRect(bounds, 6.0, 6.0);
}

void SettingsGroupCard::changeEvent(QEvent* event) {
    if (event->type() == QEvent::PaletteChange) {
        applyTheme();
    }
    QFrame::changeEvent(event);
}

void SettingsGroupCard::applyTheme() {
    for (QFrame* divider : dividers_) {
        if (divider) {
            styleDivider(divider);
        }
    }
    update();
}

void SettingsGroupCard::styleDivider(QFrame* divider) const {
    const QString borderHex = common::theme_ui::subtleBorderColor(palette()).name(QColor::HexRgb);
    divider->setStyleSheet(QStringLiteral(
        "QFrame#settingsGroupDivider { background-color: %1; border: none; margin: 0 14px; }")
        .arg(borderHex));
}

} // namespace ui::views::settings
