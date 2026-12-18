// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include <gtest/gtest.h>

#include "../../../ui/common/AppIcons.h"
#include "../../../ui/widgets/DisclaimerDialog.h"

#include <QColor>
#include <QImage>
#include <QLabel>
#include <QPixmap>
#include <array>

namespace {

using ui::common::AppIcon;

TEST(AppIconsTest, AllEnumIconsLoadAndTintWithTransparentBackground) {
    constexpr std::array<AppIcon, 27> kAllIcons = {
        AppIcon::Modbus,
        AppIcon::Network,
        AppIcon::Serial,
        AppIcon::Analyzer,
        AppIcon::Utilities,
        AppIcon::Settings,
        AppIcon::PanelLeftClose,
        AppIcon::PanelLeftOpen,
        AppIcon::Language,
        AppIcon::ThemeAuto,
        AppIcon::ThemeLight,
        AppIcon::ThemeDark,
        AppIcon::ChevronRight,
        AppIcon::ArrowLeft,
        AppIcon::ExternalLink,
        AppIcon::Palette,
        AppIcon::Sliders,
        AppIcon::FileText,
        AppIcon::Scale,
        AppIcon::Info,
        AppIcon::RefreshCw,
        AppIcon::GitBranch,
        AppIcon::Code,
        AppIcon::Check,
        AppIcon::GitHub,
        AppIcon::CircleDot,
        AppIcon::Blocks,
    };

    const QColor tintColor(0x25, 0x63, 0xEB);
    for (const AppIcon iconKind : kAllIcons) {
        const QIcon icon = ui::common::loadIcon(iconKind, tintColor, 24);
        ASSERT_FALSE(icon.isNull());

        const QPixmap pm24 = icon.pixmap(24, 24);
        ASSERT_FALSE(pm24.isNull());
        EXPECT_EQ(pm24.deviceIndependentSize(), QSizeF(24.0, 24.0));

        // Selected mode must keep the exact vector tint without Qt style wash-out.
        const QPixmap pmSelected = icon.pixmap(QSize(24, 24), QIcon::Selected, QIcon::On);
        ASSERT_FALSE(pmSelected.isNull());
        EXPECT_EQ(pmSelected.toImage(), pm24.toImage());

        const QImage img = pm24.toImage().convertToFormat(QImage::Format_ARGB32);
        int opaqueColoredPixels = 0;
        int transparentPixels = 0;
        for (int y = 0; y < img.height(); ++y) {
            for (int x = 0; x < img.width(); ++x) {
                const QColor px = img.pixelColor(x, y);
                if (px.alpha() == 0) {
                    ++transparentPixels;
                } else if (px.alpha() >= 200) {
                    EXPECT_NEAR(px.red(), tintColor.red(), 2);
                    EXPECT_NEAR(px.green(), tintColor.green(), 2);
                    EXPECT_NEAR(px.blue(), tintColor.blue(), 2);
                    ++opaqueColoredPixels;
                }
            }
        }
        EXPECT_GT(opaqueColoredPixels, 10);
        EXPECT_GT(transparentPixels, 10);

        const QIcon smallIcon = ui::common::loadIcon(iconKind, tintColor, 16);
        ASSERT_FALSE(smallIcon.isNull());
        EXPECT_EQ(smallIcon.pixmap(16, 16).deviceIndependentSize(), QSizeF(16.0, 16.0));
    }
}

TEST(AppIconsTest, DisclaimerDialogRendersLanguageIcon) {
    ui::widgets::DisclaimerDialog dialog;
    auto* iconLabel = dialog.findChild<QLabel*>(QStringLiteral("disclaimerLanguageIconLabel"));
    ASSERT_NE(iconLabel, nullptr);
    const QPixmap pm = iconLabel->pixmap(Qt::ReturnByValue);
    ASSERT_FALSE(pm.isNull());
    EXPECT_EQ(pm.deviceIndependentSize(), QSizeF(16.0, 16.0));
}

} // namespace
