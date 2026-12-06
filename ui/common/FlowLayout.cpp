// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "FlowLayout.h"

#include <QWidget>
#include <QtGlobal>
#include <algorithm>

namespace ui::common {

FlowLayout::FlowLayout(QWidget* parent, int margin, int hSpacing, int vSpacing)
    : QLayout(parent), hSpace_(hSpacing), vSpace_(vSpacing) {
    setContentsMargins(margin, margin, margin, margin);
}

FlowLayout::FlowLayout(int margin, int hSpacing, int vSpacing)
    : hSpace_(hSpacing), vSpace_(vSpacing) {
    setContentsMargins(margin, margin, margin, margin);
}

FlowLayout::~FlowLayout() {
    while (QLayoutItem* item = takeAt(0)) {
        delete item;
    }
}

void FlowLayout::addItem(QLayoutItem* item) {
    itemList_.append(item);
}

int FlowLayout::horizontalSpacing() const {
    return (hSpace_ >= 0) ? hSpace_ : smartSpacing(QStyle::PM_LayoutHorizontalSpacing);
}

int FlowLayout::verticalSpacing() const {
    return (vSpace_ >= 0) ? vSpace_ : smartSpacing(QStyle::PM_LayoutVerticalSpacing);
}

Qt::Orientations FlowLayout::expandingDirections() const {
    return {};
}

bool FlowLayout::hasHeightForWidth() const {
    return true;
}

int FlowLayout::heightForWidth(int width) const {
    return doLayout(QRect(0, 0, width, 0), true);
}

int FlowLayout::count() const {
    return static_cast<int>(itemList_.size());
}

QLayoutItem* FlowLayout::itemAt(int index) const {
    return itemList_.value(index);
}

QLayoutItem* FlowLayout::takeAt(int index) {
    if (index >= 0 && index < itemList_.size()) {
        return itemList_.takeAt(index);
    }
    return nullptr;
}

void FlowLayout::setGeometry(const QRect& rect) {
    QLayout::setGeometry(rect);
    (void)doLayout(rect, false);
}

QSize FlowLayout::sizeHint() const {
    int totalWidth = 0;
    int maxHeight = 0;
    int visibleCount = 0;
    for (const QLayoutItem* item : itemList_) {
        const QWidget* wid = item->widget();
        if (wid && wid->isHidden()) continue;
        const QSize hint = item->sizeHint();
        int spaceX = horizontalSpacing();
        if (spaceX < 0 && wid) {
            spaceX = wid->style()->layoutSpacing(QSizePolicy::PushButton, QSizePolicy::PushButton, Qt::Horizontal);
        }
        if (visibleCount > 0 && spaceX > 0) totalWidth += spaceX;
        totalWidth += hint.width();
        maxHeight = std::max(maxHeight, hint.height());
        ++visibleCount;
    }
    const QMargins margins = contentsMargins();
    return QSize(totalWidth + margins.left() + margins.right(),
                 maxHeight + margins.top() + margins.bottom());
}

QSize FlowLayout::minimumSize() const {
    QSize size;
    for (const QLayoutItem* item : itemList_) {
        size = size.expandedTo(item->minimumSize());
    }
    const QMargins margins = contentsMargins();
    size += QSize(margins.left() + margins.right(), margins.top() + margins.bottom());
    return size;
}

int FlowLayout::doLayout(const QRect& rect, bool testOnly) const {
    int left = 0;
    int top = 0;
    int right = 0;
    int bottom = 0;
    getContentsMargins(&left, &top, &right, &bottom);
    const QRect effectiveRect = rect.adjusted(+left, +top, -right, -bottom);
    int x = effectiveRect.x();
    int y = effectiveRect.y();
    int lineHeight = 0;

    for (QLayoutItem* item : itemList_) {
        const QWidget* wid = item->widget();
        if (wid && wid->isHidden()) continue;
        int spaceX = horizontalSpacing();
        if (spaceX == -1 && wid) {
            spaceX = wid->style()->layoutSpacing(QSizePolicy::PushButton, QSizePolicy::PushButton, Qt::Horizontal);
        }
        int spaceY = verticalSpacing();
        if (spaceY == -1 && wid) {
            spaceY = wid->style()->layoutSpacing(QSizePolicy::PushButton, QSizePolicy::PushButton, Qt::Vertical);
        }
        const QSize itemSize = item->sizeHint();
        int nextX = x + itemSize.width() + spaceX;
        if (nextX - spaceX > effectiveRect.x() + effectiveRect.width() && lineHeight > 0) {
            x = effectiveRect.x();
            y += lineHeight + spaceY;
            nextX = x + itemSize.width() + spaceX;
            lineHeight = 0;
        }
        if (!testOnly) {
            item->setGeometry(QRect(QPoint(x, y), itemSize));
        }
        x = nextX;
        lineHeight = std::max(lineHeight, itemSize.height());
    }
    return y + lineHeight - rect.y() + bottom;
}

int FlowLayout::smartSpacing(QStyle::PixelMetric pm) const {
    QObject* p = parent();
    if (!p) return -1;
    if (p->isWidgetType()) {
        auto* pw = static_cast<QWidget*>(p);
        return pw->style()->pixelMetric(pm, nullptr, pw);
    }
    return static_cast<QLayout*>(p)->spacing();
}

} // namespace ui::common
