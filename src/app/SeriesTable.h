#pragma once

#include <QTableWidget>

class SeriesTable : public QTableWidget
{
    Q_OBJECT

public:
    explicit SeriesTable(QWidget *parent = nullptr);

    void setRows(const QVector<QStringList> &rows);
    QVector<QStringList> rows() const;
    bool setDelimitedText(const QString &text, const QString &delimiter = QString(),
        QString *errorMessage = nullptr, int maximumRows = 0, bool *truncated = nullptr);
    void setAutomaticRowGrowth(bool enabled);
    bool automaticRowGrowth() const;
    bool saveFile(const QString &fileName, QString *errorMessage = nullptr) const;
    bool loadFile(const QString &fileName, QString *errorMessage = nullptr);

protected:
    bool event(QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    void appendEmptyRow();
    void insertRow();
    void deleteSelectedRows();
    void showContextMenu(const QPoint &globalPosition);
    void copySelection();
    void pasteSelection();
    void ensureTrailingRow();
    void fillVisibleRows();
    void handleItemChanged(QTableWidgetItem *item);
    void updateRowFilled(int row);
    void updateLastFilledRow();

    bool m_updating = false;
    bool m_automaticRowGrowth = true;
    QVector<bool> m_rowFilled;
    int m_lastFilledRow = -1;
};
