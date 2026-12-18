// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include <QColor>
#include <QIcon>

namespace ui::common {

enum class AppIcon {
    Modbus,
    Network,
    Serial,
    Analyzer,
    Utilities,
    Settings,
    PanelLeftClose,
    PanelLeftOpen,
    Language,
    ThemeAuto,
    ThemeLight,
    ThemeDark,
    ChevronRight,
    ArrowLeft,
    ExternalLink,
    Palette,
    Sliders,
    FileText,
    Scale,
    Info,
    RefreshCw,
    GitBranch,
    Code,
    Check,
    GitHub,
    CircleDot,
    Blocks
};

// Role: Stateless SVG icon loader and theme-aware monochrome rasterizer.
// Thread-safety: GUI thread only (uses QPixmap/QPainter).
// Ownership: Returns value-type QIcon containing 1x and 2x DPR pixmaps.
[[nodiscard]] QIcon loadIcon(AppIcon icon, const QColor& color, int logicalSize = 24);
[[nodiscard]] QIcon loadBadgedIcon(AppIcon icon, const QColor& color, const QColor& badgeColor, int logicalSize = 24);

} // namespace ui::common
