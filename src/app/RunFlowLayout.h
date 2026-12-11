#pragma once

#include <QLayout>

class RunFlowLayout : public QLayout
{
public:
    explicit RunFlowLayout(QWidget *parent = nullptr);
    ~RunFlowLayout() override;

    void addItem(QLayoutItem *item) override;
    int count() const override;
    QLayoutItem *itemAt(int index) const override;
    QLayoutItem *takeAt(int index) override;
    Qt::Orientations expandingDirections() const override;
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override;
    QSize sizeHint() const override;
    QSize minimumSize() const override;
    void setGeometry(const QRect &rect) override;

private:
    int layoutHeight(const QRect &rect, bool apply) const;
    QVector<QLayoutItem *> m_items;
};
