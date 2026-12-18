// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include "common/AppIcons.h"

#include <QAbstractButton>
#include <QFrame>
#include <QString>
#include <optional>
#include <vector>

class QEvent;
class QHBoxLayout;
class QKeyEvent;
class QLabel;
class QMouseEvent;
class QPaintEvent;
class QVBoxLayout;
class QWidget;

namespace ui::views::settings {

// Role: Builds a consistent section header label shared across SettingsPage and AboutUpdateView.
// Thread-safety: GUI thread only.
// Ownership: Returned QLabel is parented to caller's parent widget when provided.
[[nodiscard]] QLabel* createSettingsSectionHeader(const QString& text, QWidget* parent = nullptr);

// Role: Stateless QPalette-driven toggle switch with synchronous state transitions for deterministic headless testing.
// Thread-safety: Single-threaded; bound to the GUI thread.
// Ownership: Standard QWidget parent-child ownership.
class SettingsSwitch final : public QAbstractButton {
    Q_OBJECT

public:
    explicit SettingsSwitch(QWidget* parent = nullptr);

    [[nodiscard]] QSize sizeHint() const override;
    [[nodiscard]] QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;
    void changeEvent(QEvent* event) override;
};

// Role: Interactive or control-hosting row inside a SettingsGroupCard
//   (leading icon, title/subtitle, summary/badge, control, trailing icon).
// Thread-safety: Single-threaded; bound to the GUI thread.
// Ownership: Standard QWidget parent-child ownership; reparents widget passed to setRightWidget().
class SettingsItemRow final : public QFrame {
    Q_OBJECT

public:
    explicit SettingsItemRow(QWidget* parent = nullptr);

    void setIcon(std::optional<common::AppIcon> icon);
    void setTitle(const QString& title);
    void setSubtitle(const QString& subtitle);
    void setSummaryText(const QString& summary);
    void setBadgeVisible(bool visible);
    void setTrailingIcon(std::optional<common::AppIcon> icon);
    void setRightWidget(QWidget* widget);
    void setClickable(bool clickable);
    [[nodiscard]] bool isClickable() const noexcept { return clickable_; }

signals:
    void clicked();

protected:
    void paintEvent(QPaintEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    void setupUi();
    void applyTheme();
    void updateIcons();

    QHBoxLayout* rootLayout_ = nullptr;
    QLabel* iconLabel_ = nullptr;
    QLabel* titleLabel_ = nullptr;
    QLabel* subtitleLabel_ = nullptr;
    QWidget* badgeDot_ = nullptr;
    QLabel* summaryLabel_ = nullptr;
    QWidget* rightWidget_ = nullptr;
    QLabel* trailingIconLabel_ = nullptr;
    int trailingInsertIndex_ = -1;

    std::optional<common::AppIcon> leadingIcon_;
    std::optional<common::AppIcon> trailingIcon_;
    bool badgeVisible_ = false;
    bool clickable_ = false;
    bool hovered_ = false;
    bool pressed_ = false;
};

// Role: Rounded surface card that arranges SettingsItemRow or custom body widgets with theme-aware hairline dividers.
// Thread-safety: Single-threaded; bound to the GUI thread.
// Ownership: Standard QWidget parent-child ownership.
class SettingsGroupCard final : public QFrame {
    Q_OBJECT

public:
    explicit SettingsGroupCard(QWidget* parent = nullptr);

    void addRowWidget(QWidget* widget);
    [[nodiscard]] int rowCount() const noexcept { return rowCount_; }

protected:
    void paintEvent(QPaintEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    void applyTheme();
    void styleDivider(QFrame* divider) const;

    QVBoxLayout* layout_ = nullptr;
    std::vector<QFrame*> dividers_;
    int rowCount_ = 0;
};

} // namespace ui::views::settings
