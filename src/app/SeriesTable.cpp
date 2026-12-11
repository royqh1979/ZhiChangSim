#include "SeriesTable.h"

#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QFile>
#include <QFileInfo>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QKeyEvent>
#include <QMenu>
#include <QMessageBox>
#include <QResizeEvent>
#include <QScrollBar>
#include <QSet>
#include <QShowEvent>
#include <QTextStream>

#include <algorithm>

namespace {

QChar detectDelimiter(const QString &text)
{
    int tabs = 0;
    int commas = 0;
    int semicolons = 0;
    bool quoted = false;
    for (int index = 0; index < text.size(); ++index) {
        const QChar c = text[index];
        if (c == QChar('"')) {
            if (quoted && index + 1 < text.size() && text[index + 1] == QChar('"'))
                ++index;
            else
                quoted = !quoted;
        } else if (!quoted) {
            if (c == QChar('\t'))
                ++tabs;
            else if (c == QChar(','))
                ++commas;
            else if (c == QChar(';'))
                ++semicolons;
        }
    }
    if (tabs > 0 && tabs >= commas && tabs >= semicolons)
        return QChar('\t');
    if (semicolons > commas)
        return QChar(';');
    return QChar(',');
}

QStringList parseDelimitedRow(const QString &text, int &position, QChar delimiter, bool &closed)
{
    QStringList cells;
    QString cell;
    bool quoted = false;
    closed = true;
    while (position < text.size()) {
        const QChar c = text[position++];
        if (quoted) {
            if (c == QChar('"')) {
                if (position < text.size() && text[position] == QChar('"')) {
                    ++position;
                    cell.push_back(QChar('"'));
                } else {
                    quoted = false;
                }
            } else {
                cell.push_back(c);
            }
            continue;
        }
        if (c == QChar('"')) {
            quoted = true;
        } else if (c == delimiter) {
            cells.push_back(cell);
            cell.clear();
        } else if (c == QChar('\n') || c == QChar('\r')) {
            if (c == QChar('\r') && position < text.size() && text[position] == QChar('\n'))
                ++position;
            cells.push_back(cell);
            return cells;
        } else {
            cell.push_back(c);
        }
    }
    closed = !quoted;
    cells.push_back(cell);
    return cells;
}

bool parseDelimitedText(const QString &text, const QString &delimiter, QVector<QStringList> &rows,
    QString *errorMessage, int maximumRows, bool *truncated)
{
    rows.clear();
    if (truncated)
        *truncated = false;
    const QChar separator = delimiter.isEmpty() ? detectDelimiter(text) : delimiter.at(0);
    int position = 0;
    while (position < text.size() && (maximumRows <= 0 || rows.size() < maximumRows)) {
        bool closed = false;
        rows.push_back(parseDelimitedRow(text, position, separator, closed));
        if (!closed) {
            if (errorMessage)
                *errorMessage = QObject::tr("Unclosed quoted cell at row %1.").arg(rows.size());
            rows.clear();
            return false;
        }
    }
    if (truncated)
        *truncated = position < text.size();
    return true;
}

int requiredColumnCount(const QVector<QStringList> &rows)
{
    int count = 0;
    for (const QStringList &row : rows)
        count = qMax(count, row.size());
    return count;
}

QString columnLabel(int column)
{
    QString label;
    int value = column + 1;
    while (value > 0) {
        --value;
        label.prepend(QChar('A' + value % 26));
        value /= 26;
    }
    return label;
}

} // namespace

SeriesTable::SeriesTable(QWidget *parent)
    : QTableWidget(parent)
{
    setSelectionMode(QAbstractItemView::ExtendedSelection);
    setSelectionBehavior(QAbstractItemView::SelectItems);
    connect(this, &QTableWidget::itemChanged, this, &SeriesTable::handleItemChanged);
    connect(verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int) { fillVisibleRows(); });
    verticalHeader()->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(verticalHeader(), &QHeaderView::customContextMenuRequested, this, [this](const QPoint &position) {
        const int row = verticalHeader()->logicalIndexAt(position);
        if (row < 0)
            return;
        setCurrentCell(row, qMax(0, currentColumn()));
        selectRow(row);
        showContextMenu(verticalHeader()->mapToGlobal(position));
    });
    appendEmptyRow();
}

void SeriesTable::setRows(const QVector<QStringList> &rows)
{
    int contentRows = rows.size();
    while (contentRows > 0) {
        const QStringList &row = rows[contentRows - 1];
        const bool empty = std::all_of(row.begin(), row.end(), [](const QString &value) { return value.isEmpty(); });
        if (!empty)
            break;
        --contentRows;
    }
    m_updating = true;
    clearContents();
    setRowCount(0);
    m_rowFilled.clear();
    m_lastFilledRow = -1;
    for (int index = 0; index < contentRows; ++index) {
        const QStringList &row = rows[index];
        QTableWidget::insertRow(index);
        const bool filled = std::any_of(row.begin(), row.end(), [](const QString &value) { return !value.isEmpty(); });
        m_rowFilled.push_back(filled);
        if (filled)
            m_lastFilledRow = index;
        for (int column = 0; column < columnCount() && column < row.size(); ++column)
            setItem(index, column, new QTableWidgetItem(row[column]));
    }
    m_updating = false;
    ensureTrailingRow();
    fillVisibleRows();
}

QVector<QStringList> SeriesTable::rows() const
{
    QVector<QStringList> result;
    const int contentRows = qMin(rowCount(), m_lastFilledRow + 1);
    result.reserve(contentRows);
    for (int row = 0; row < contentRows; ++row) {
        QStringList values;
        for (int column = 0; column < columnCount(); ++column) {
            const QTableWidgetItem *cell = item(row, column);
            values.push_back(cell ? cell->text() : QString());
        }
        result.push_back(values);
    }
    return result;
}

bool SeriesTable::setDelimitedText(const QString &text, const QString &delimiter, QString *errorMessage,
    int maximumRows, bool *truncated)
{
    QVector<QStringList> parsed;
    if (!parseDelimitedText(text, delimiter, parsed, errorMessage, maximumRows, truncated))
        return false;
    setColumnCount(requiredColumnCount(parsed));
    QStringList headers;
    for (int column = 0; column < columnCount(); ++column)
        headers.push_back(columnLabel(column));
    setHorizontalHeaderLabels(headers);
    setRows(parsed);
    return true;
}

void SeriesTable::setAutomaticRowGrowth(bool enabled)
{
    m_automaticRowGrowth = enabled;
    ensureTrailingRow();
}

bool SeriesTable::automaticRowGrowth() const
{
    return m_automaticRowGrowth;
}

bool SeriesTable::saveFile(const QString &fileName, QString *errorMessage) const
{
    QFile file(fileName);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        if (errorMessage)
            *errorMessage = file.errorString();
        return false;
    }
    QTextStream output(&file);
    output.setCodec("UTF-8");
    const QChar delimiter = QFileInfo(fileName).suffix().compare(QStringLiteral("csv"), Qt::CaseInsensitive) == 0
        ? QChar(',') : QChar('\t');
    for (const QStringList &row : rows()) {
        QStringList encoded;
        for (const QString &value : row) {
            QString cell = value;
            if (cell.contains(delimiter) || cell.contains(QChar('\n')) || cell.contains(QChar('\r')) || cell.contains(QChar('"'))) {
                cell.replace(QChar('"'), QStringLiteral("\"\""));
                cell = QChar('"') + cell + QChar('"');
            }
            encoded.push_back(cell);
        }
        output << encoded.join(delimiter) << '\n';
    }
    output.flush();
    if (file.error() != QFileDevice::NoError) {
        if (errorMessage)
            *errorMessage = file.errorString();
        return false;
    }
    return true;
}

bool SeriesTable::loadFile(const QString &fileName, QString *errorMessage)
{
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (errorMessage)
            *errorMessage = file.errorString();
        return false;
    }
    QTextStream input(&file);
    input.setCodec("UTF-8");
    const QString suffix = QFileInfo(fileName).suffix();
    const QString delimiter = suffix.compare(QStringLiteral("csv"), Qt::CaseInsensitive) == 0
        ? QStringLiteral(",") : suffix.compare(QStringLiteral("tab"), Qt::CaseInsensitive) == 0
            || suffix.compare(QStringLiteral("tsv"), Qt::CaseInsensitive) == 0 ? QStringLiteral("\t") : QString();
    QVector<QStringList> loaded;
    if (!parseDelimitedText(input.readAll(), delimiter, loaded, errorMessage, 0, nullptr))
        return false;
    if (requiredColumnCount(loaded) > this->columnCount()) {
        if (errorMessage)
            *errorMessage = tr("The file has more columns than this table.");
        return false;
    }
    setRows(loaded);
    return true;
}

void SeriesTable::appendEmptyRow()
{
    const int row = rowCount();
    QTableWidget::insertRow(row);
    m_rowFilled.push_back(false);
    for (int column = 0; column < columnCount(); ++column)
        setItem(row, column, new QTableWidgetItem);
}

void SeriesTable::insertRow()
{
    if (editTriggers() == QAbstractItemView::NoEditTriggers)
        return;
    const int row = currentRow() >= 0 ? currentRow() : qMax(0, rowCount() - 1);
    QTableWidget::insertRow(row);
    m_rowFilled.insert(row, false);
    if (row <= m_lastFilledRow)
        ++m_lastFilledRow;
    for (int column = 0; column < columnCount(); ++column)
        setItem(row, column, new QTableWidgetItem);
    ensureTrailingRow();
}

void SeriesTable::deleteSelectedRows()
{
    if (editTriggers() == QAbstractItemView::NoEditTriggers)
        return;
    QSet<int> selectedRows;
    for (const QTableWidgetItem *cell : selectedItems())
        selectedRows.insert(cell->row());
    if (selectedRows.isEmpty() && currentRow() >= 0)
        selectedRows.insert(currentRow());
    if (selectedRows.isEmpty())
        return;
    const int firstDeletedRow = *std::min_element(selectedRows.constBegin(), selectedRows.constEnd());
    const int column = qMax(0, currentColumn());
    QVector<int> ordered(selectedRows.begin(), selectedRows.end());
    std::sort(ordered.begin(), ordered.end(), std::greater<int>());
    for (int row : ordered) {
        removeRow(row);
        if (row < m_rowFilled.size())
            m_rowFilled.remove(row);
    }
    updateLastFilledRow();
    ensureTrailingRow();
    fillVisibleRows();
    if (rowCount() > 0)
        setCurrentCell(qMin(firstDeletedRow, rowCount() - 1), column, QItemSelectionModel::ClearAndSelect);
}

void SeriesTable::copySelection()
{
    QTableWidgetSelectionRange area;
    bool hasArea = false;
    for (const QTableWidgetSelectionRange &range : selectedRanges()) {
        area = !hasArea ? range : QTableWidgetSelectionRange(qMin(area.topRow(), range.topRow()),
            qMin(area.leftColumn(), range.leftColumn()), qMax(area.bottomRow(), range.bottomRow()),
            qMax(area.rightColumn(), range.rightColumn()));
        hasArea = true;
    }
    if (!hasArea && currentRow() >= 0 && currentColumn() >= 0) {
        area = QTableWidgetSelectionRange(currentRow(), currentColumn(), currentRow(), currentColumn());
        hasArea = true;
    }
    if (!hasArea)
        return;
    QStringList lines;
    for (int row = area.topRow(); row <= area.bottomRow(); ++row) {
        QStringList cells;
        for (int column = area.leftColumn(); column <= area.rightColumn(); ++column) {
            const QTableWidgetItem *cell = item(row, column);
            QString text = cell ? cell->text() : QString();
            if (text.contains(QChar('\t')) || text.contains(QChar('\n')) || text.contains(QChar('\r')) || text.contains(QChar('"')))
                text = QChar('"') + QString(text).replace(QChar('"'), QStringLiteral("\"\"")) + QChar('"');
            cells.push_back(text);
        }
        lines.push_back(cells.join(QChar('\t')));
    }
    QApplication::clipboard()->setText(lines.join(QChar('\n')));
}

void SeriesTable::pasteSelection()
{
    if (editTriggers() == QAbstractItemView::NoEditTriggers)
        return;
    const QString text = QApplication::clipboard()->text();
    if (text.isEmpty())
        return;
    QVector<QStringList> pasted;
    QString error;
    if (!parseDelimitedText(text, QString(), pasted, &error, 0, nullptr)) {
        QMessageBox::warning(this, tr("Paste error"), error);
        return;
    }
    if (pasted.isEmpty())
        return;
    const int startRow = qMax(0, currentRow());
    const int startColumn = qMax(0, currentColumn());
    if (startColumn + requiredColumnCount(pasted) > this->columnCount()) {
        QMessageBox::warning(this, tr("Paste error"), tr("The pasted region has too many columns."));
        return;
    }
    m_updating = true;
    const int requiredRows = startRow + pasted.size();
    while (rowCount() < requiredRows)
        appendEmptyRow();
    for (int row = 0; row < pasted.size(); ++row) {
        for (int column = 0; column < pasted[row].size(); ++column)
            setItem(startRow + row, startColumn + column, new QTableWidgetItem(pasted[row][column]));
    }
    m_updating = false;
    for (int row = 0; row < pasted.size(); ++row)
        updateRowFilled(startRow + row);
    ensureTrailingRow();
    fillVisibleRows();
}

void SeriesTable::ensureTrailingRow()
{
    if (!m_automaticRowGrowth)
        return;
    if (rowCount() == 0 || m_lastFilledRow == rowCount() - 1) {
        m_updating = true;
        appendEmptyRow();
        m_updating = false;
    }
}

void SeriesTable::handleItemChanged(QTableWidgetItem *item)
{
    if (m_updating || !item)
        return;
    updateRowFilled(item->row());
    if (item->row() == rowCount() - 1 && !item->text().isEmpty())
        ensureTrailingRow();
}

void SeriesTable::updateRowFilled(int row)
{
    if (row < 0 || row >= rowCount())
        return;
    while (m_rowFilled.size() < rowCount())
        m_rowFilled.push_back(false);
    bool filled = false;
    for (int column = 0; column < columnCount() && !filled; ++column) {
        const QTableWidgetItem *cell = item(row, column);
        filled = cell && !cell->text().isEmpty();
    }
    m_rowFilled[row] = filled;
    if (filled && row > m_lastFilledRow)
        m_lastFilledRow = row;
    else if (!filled && row == m_lastFilledRow)
        updateLastFilledRow();
}

void SeriesTable::updateLastFilledRow()
{
    m_lastFilledRow = qMin(m_lastFilledRow, qMin(rowCount(), m_rowFilled.size()) - 1);
    while (m_lastFilledRow >= 0 && !m_rowFilled[m_lastFilledRow])
        --m_lastFilledRow;
}

void SeriesTable::fillVisibleRows()
{
    if (m_updating || !m_automaticRowGrowth)
        return;
    const int rowHeight = qMax(1, verticalHeader()->defaultSectionSize());
    const int visibleRows = viewport()->height() / rowHeight + 2;
    int firstVisible = rowAt(0);
    if (firstVisible < 0)
        firstVisible = verticalScrollMode() == QAbstractItemView::ScrollPerPixel
            ? verticalScrollBar()->value() / rowHeight : verticalScrollBar()->value();
    const int target = qMax(rowCount(), qMax(0, firstVisible) + visibleRows);
    m_updating = true;
    while (rowCount() < target)
        appendEmptyRow();
    m_updating = false;
}

bool SeriesTable::event(QEvent *event)
{
    if (event->type() == QEvent::ShortcutOverride) {
        auto *key = static_cast<QKeyEvent *>(event);
        if (key->matches(QKeySequence::Copy)) {
            event->accept();
            return true;
        }
    }
    return QTableWidget::event(event);
}

void SeriesTable::keyPressEvent(QKeyEvent *event)
{
    if (event->matches(QKeySequence::Copy)) {
        copySelection();
        event->accept();
        return;
    }
    if (event->matches(QKeySequence::Paste)) {
        pasteSelection();
        event->accept();
        return;
    }
    if (m_automaticRowGrowth && event->key() == Qt::Key_Down && event->modifiers() == Qt::NoModifier
        && currentRow() == rowCount() - 1) {
        const int row = rowCount();
        m_updating = true;
        appendEmptyRow();
        m_updating = false;
        setCurrentCell(row, currentColumn());
        event->accept();
        return;
    }
    if ((event->key() == Qt::Key_Delete || event->key() == Qt::Key_Backspace)
        && editTriggers() != QAbstractItemView::NoEditTriggers) {
        QList<QTableWidgetItem *> cells = selectedItems();
        if (cells.isEmpty() && currentItem())
            cells.push_back(currentItem());
        for (QTableWidgetItem *cell : cells)
            cell->setText(QString());
        event->accept();
        return;
    }
    QTableWidget::keyPressEvent(event);
}

void SeriesTable::showEvent(QShowEvent *event)
{
    QTableWidget::showEvent(event);
    fillVisibleRows();
}

void SeriesTable::resizeEvent(QResizeEvent *event)
{
    QTableWidget::resizeEvent(event);
    fillVisibleRows();
}

void SeriesTable::contextMenuEvent(QContextMenuEvent *event)
{
    showContextMenu(event->globalPos());
}

void SeriesTable::showContextMenu(const QPoint &globalPosition)
{
    auto *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    QAction *insert = menu->addAction(tr("Insert row"));
    QAction *remove = menu->addAction(tr("Delete rows"));
    menu->addSeparator();
    QAction *copy = menu->addAction(tr("Copy"));
    QAction *paste = menu->addAction(tr("Paste"));
    insert->setObjectName(QStringLiteral("insertRowAction"));
    remove->setObjectName(QStringLiteral("deleteRowsAction"));
    copy->setObjectName(QStringLiteral("copyRangeAction"));
    paste->setObjectName(QStringLiteral("pasteRangeAction"));
    const bool editable = editTriggers() != QAbstractItemView::NoEditTriggers;
    insert->setEnabled(editable);
    remove->setEnabled(editable);
    paste->setEnabled(editable);
    connect(insert, &QAction::triggered, this, &SeriesTable::insertRow);
    connect(remove, &QAction::triggered, this, &SeriesTable::deleteSelectedRows);
    connect(copy, &QAction::triggered, this, &SeriesTable::copySelection);
    connect(paste, &QAction::triggered, this, &SeriesTable::pasteSelection);
    menu->popup(globalPosition);
}
