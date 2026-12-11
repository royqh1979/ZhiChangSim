#include "RunFlowLayout.h"

#include <QStyle>
#include <QWidget>

RunFlowLayout::RunFlowLayout(QWidget *parent)
    : QLayout(parent)
{
    setContentsMargins(2, 2, 2, 2);
    setSpacing(4);
}

RunFlowLayout::~RunFlowLayout()
{
    QLayoutItem *item = nullptr;
    while ((item = takeAt(0)))
        delete item;
}

void RunFlowLayout::addItem(QLayoutItem *item)
{
    m_items.push_back(item);
}

int RunFlowLayout::count() const
{
    return m_items.size();
}

QLayoutItem *RunFlowLayout::itemAt(int index) const
{
    return index >= 0 && index < m_items.size() ? m_items[index] : nullptr;
}

QLayoutItem *RunFlowLayout::takeAt(int index)
{
    return index >= 0 && index < m_items.size() ? m_items.takeAt(index) : nullptr;
}

Qt::Orientations RunFlowLayout::expandingDirections() const
{
    return {};
}

QSize RunFlowLayout::sizeHint() const
{
    return minimumSize();
}

QSize RunFlowLayout::minimumSize() const
{
    QSize size;
    for (QLayoutItem *item : m_items)
        size = size.expandedTo(item->minimumSize());
    const QMargins margins = contentsMargins();
    return size + QSize(margins.left() + margins.right(), margins.top() + margins.bottom());
}

int RunFlowLayout::heightForWidth(int width) const
{
    return layoutHeight(QRect(0, 0, width, 0), false);
}

void RunFlowLayout::setGeometry(const QRect &rect)
{
    QLayout::setGeometry(rect);
    layoutHeight(rect, true);
}

int RunFlowLayout::layoutHeight(const QRect &rect, bool apply) const
{
    if (m_items.isEmpty())
        return 0;
    const QMargins margins = contentsMargins();
    int x = rect.x() + margins.left();
    int y = rect.y() + margins.top();
    int lineHeight = 0;
    const int right = rect.right() - margins.right();
    for (QLayoutItem *item : m_items) {
        const QSize hint = item->sizeHint();
        const int width = qMin(hint.width(), qMax(1, right - x + 1));
        const int nextX = x + width + spacing();
        if (nextX - spacing() > right && lineHeight > 0) {
            x = rect.x() + margins.left();
            y += lineHeight + spacing();
            lineHeight = 0;
        }
        if (apply)
            item->setGeometry(QRect(QPoint(x, y), QSize(qMin(hint.width(), qMax(1, right - margins.left())), hint.height())));
        x += qMin(hint.width(), qMax(1, right - margins.left())) + spacing();
        lineHeight = qMax(lineHeight, hint.height());
    }
    return y + lineHeight - rect.y() + margins.bottom();
}
