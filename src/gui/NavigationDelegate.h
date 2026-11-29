// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QPainter>
#include <QStyledItemDelegate>

namespace v4w::gui {
// Some native styles expand hover/selection panels beyond the item rectangle.
// Clip each navigation row so a later-painted hover cannot cover its neighbour.
class NavigationDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override {
        // Spacer rows (no flags) exist only to push an entry to the bottom.
        // Painting them would show a hover band that looks like a real entry.
        if (!(index.flags() & Qt::ItemIsEnabled)) return;
        painter->save();
        painter->setClipRect(option.rect, Qt::IntersectClip);
        QStyledItemDelegate::paint(painter, option, index);
        painter->restore();
    }
    QSize sizeHint(const QStyleOptionViewItem &option,
                   const QModelIndex &index) const override {
        QSize size = QStyledItemDelegate::sizeHint(option, index);
        size.setHeight(std::max(size.height(), option.fontMetrics.height() + 20));
        return size;
    }
};
} // namespace v4w::gui
