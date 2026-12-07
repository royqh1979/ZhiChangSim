#include "EquationEditor.h"

#include <core/Document.h>
#include <core/Identifier.h>
#include <core/formula/Function.h>

#include <QAbstractItemModel>
#include <QAbstractItemView>
#include <QCompleter>
#include <QKeyEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QResizeEvent>
#include <QScrollBar>
#include <QSizePolicy>
#include <QStandardItemModel>
#include <QTextBlock>
#include <QTextCharFormat>

namespace {

QColor constantColor()
{
    return QColor(217, 119, 6);
}

int unmatchedQuote(const QString &text)
{
    int quote = -1;
    bool escaped = false;
    for (int index = 0; index < text.size(); ++index) {
        const QChar c = text[index];
        if (escaped) {
            escaped = false;
        } else if (quote >= 0 && c == QChar('\\')) {
            escaped = true;
        } else if (c == QChar('"')) {
            quote = quote >= 0 ? -1 : index;
        }
    }
    return quote;
}

int completionStart(const QString &before)
{
    const int quote = unmatchedQuote(before);
    if (quote >= 0)
        return quote;
    int start = before.size();
    while (start > 0) {
        const QChar c = before[start - 1];
        if (!c.isLetterOrNumber() && c != QChar('_') && c != QChar(' '))
            break;
        --start;
    }
    while (start < before.size() && before[start] == QChar(' '))
        ++start;
    return start;
}

void appendBuiltinSymbols(QVector<QPair<QString, QColor>> &names, QHash<QString, QColor> &colors)
{
    const QColor color(79, 70, 229);
    for (const QString &name : qds::core::builtinFunctionNames()) {
        names.push_back({name, color});
        colors.insert(qds::core::builtinFunctionNameKey(name), color);
    }
}

} // namespace

class LineNumberArea : public QWidget
{
public:
    explicit LineNumberArea(EquationEditor *editor)
        : QWidget(editor)
        , m_editor(editor)
    {
    }

    QSize sizeHint() const override
    {
        return QSize(m_editor->lineNumberAreaWidth(), 0);
    }

protected:
    void paintEvent(QPaintEvent *event) override
    {
        m_editor->paintLineNumbers(event);
    }

private:
    EquationEditor *m_editor;
};

EquationHighlighter::EquationHighlighter(QTextDocument *document)
    : QSyntaxHighlighter(document)
{
    appendBuiltinSymbols(m_symbolNames, m_symbolColors);
    rebuildPatterns();
}

void EquationHighlighter::setDocument(const qds::core::Document &document)
{
    m_symbolNames.clear();
    m_symbolColors.clear();
    appendBuiltinSymbols(m_symbolNames, m_symbolColors);
    for (const qds::core::ModelElement &element : document.model().elements()) {
        QColor color(5, 150, 105);
        switch (element.kind()) {
        case qds::core::ElementKind::Stock:
            color = QColor(37, 99, 235);
            break;
        case qds::core::ElementKind::Flow:
            color = QColor(13, 148, 136);
            break;
        case qds::core::ElementKind::Lookup:
            color = QColor(202, 138, 4);
            break;
        case qds::core::ElementKind::Data:
            color = QColor(8, 145, 178);
            break;
        case qds::core::ElementKind::Variable:
            color = document.isScalarLiteralVariable(element.id()) ? constantColor() : QColor(5, 150, 105);
            break;
        default:
            break;
        }
        m_symbolNames.push_back({element.displayName(), color});
        m_symbolColors.insert(element.nameKey(), color);
    }
    const QColor macroColor(192, 38, 211);
    for (const qds::core::MacroDefinition &macro : document.macros()) {
        m_symbolNames.push_back({macro.displayName(), macroColor});
        m_symbolColors.insert(macro.nameKey(), macroColor);
    }
    rebuildPatterns();
    rehighlight();
}

QColor EquationHighlighter::symbolColor(const QString &name) const
{
    QString decoded = name;
    if (decoded.size() >= 2 && decoded.front() == QChar('"') && decoded.back() == QChar('"')) {
        decoded = decoded.mid(1, decoded.size() - 2);
        decoded.replace(QStringLiteral("\\\""), QStringLiteral("\""));
        decoded.replace(QStringLiteral("\\\\"), QStringLiteral("\\"));
    }
    return m_symbolColors.value(qds::core::builtinFunctionNameKey(decoded));
}

void EquationHighlighter::rebuildPatterns()
{
    m_patterns.clear();
    QHash<QString, QColor> colors;
    QHash<QString, QStringList> names;
    for (const auto &symbol : m_symbolNames) {
        const QString key = symbol.second.name();
        colors.insert(key, symbol.second);
        names[key].push_back(symbol.first);
        const QString quoted = qds::core::quoteUserIdentifierIfNeeded(symbol.first);
        if (quoted != symbol.first)
            names[key].push_back(quoted);
    }
    for (auto it = names.begin(); it != names.end(); ++it) {
        QStringList alternatives = it.value();
        alternatives.removeDuplicates();
        std::sort(alternatives.begin(), alternatives.end(), [](const QString &left, const QString &right) {
            return left.size() > right.size();
        });
        QStringList escaped;
        for (const QString &name : alternatives)
            escaped.push_back(QRegularExpression::escape(name));
        m_patterns.push_back({QRegularExpression(QStringLiteral("(?<![A-Za-z0-9_$])(?:%1)(?![A-Za-z0-9_$])")
            .arg(escaped.join(QChar('|'))), QRegularExpression::CaseInsensitiveOption), colors.value(it.key())});
    }
}

void EquationHighlighter::highlightBlock(const QString &text)
{
    QTextCharFormat operatorFormat;
    operatorFormat.setForeground(QColor(124, 58, 237));
    const QRegularExpression operatorPattern(QStringLiteral("[+\\-*/^=<>()\\[\\],:;]"));
    QRegularExpressionMatchIterator operators = operatorPattern.globalMatch(text);
    while (operators.hasNext()) {
        const QRegularExpressionMatch match = operators.next();
        setFormat(match.capturedStart(), match.capturedLength(), operatorFormat);
    }
    QTextCharFormat numberFormat;
    numberFormat.setForeground(QColor(180, 83, 9));
    const QRegularExpression numberPattern(QStringLiteral("(?<![A-Za-z0-9_$])(?:\\d+(?:\\.\\d*)?|\\.\\d+)(?:[eE][+-]?\\d+)?(?![A-Za-z0-9_$])"));
    QRegularExpressionMatchIterator numbers = numberPattern.globalMatch(text);
    while (numbers.hasNext()) {
        const QRegularExpressionMatch match = numbers.next();
        setFormat(match.capturedStart(), match.capturedLength(), numberFormat);
    }
    QVector<int> symbolLengths(text.size(), 0);
    QVector<QColor> symbolColors(text.size());
    for (const SymbolPattern &pattern : m_patterns) {
        QRegularExpressionMatchIterator symbols = pattern.expression.globalMatch(text);
        while (symbols.hasNext()) {
            const QRegularExpressionMatch match = symbols.next();
            for (int offset = 0; offset < match.capturedLength(); ++offset) {
                const int position = match.capturedStart() + offset;
                if (match.capturedLength() > symbolLengths[position]) {
                    symbolLengths[position] = match.capturedLength();
                    symbolColors[position] = pattern.color;
                }
            }
        }
    }
    for (int position = 0; position < text.size(); ++position) {
        if (symbolLengths[position] > 0)
            setFormat(position, 1, symbolColors[position]);
    }
}

EquationEditor::EquationEditor(QWidget *parent)
    : QPlainTextEdit(parent)
    , m_completer(new QCompleter(this))
    , m_highlighter(new EquationHighlighter(document()))
{
    setLineWrapMode(NoWrap);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setTabChangesFocus(true);
    m_completer->setWidget(this);
    m_completer->setCaseSensitivity(Qt::CaseInsensitive);
    m_completer->setCompletionMode(QCompleter::PopupCompletion);
    m_lineNumberArea = new LineNumberArea(this);
    m_lineNumberArea->setObjectName(QStringLiteral("lineNumberArea"));
    m_lineNumberArea->hide();
    rebuildCompletionModel();
    connect(m_completer, QOverload<const QString &>::of(&QCompleter::activated),
        this, &EquationEditor::insertCompletion);
    connect(this, &QPlainTextEdit::updateRequest, this, [this](const QRect &rect, int dy) {
        if (dy)
            m_lineNumberArea->scroll(0, dy);
        else
            m_lineNumberArea->update(0, rect.y(), m_lineNumberArea->width(), rect.height());
        if (rect.contains(viewport()->rect()))
            updateLineNumberWidth();
    });
    connect(document(), &QTextDocument::blockCountChanged, this, [this](int) {
        updateLineNumberWidth();
    });
}

QSize EquationEditor::minimumSizeHint() const
{
    return QSize(160, 96);
}

QString EquationEditor::text() const
{
    return toPlainText();
}

void EquationEditor::setText(const QString &text)
{
    setPlainText(text);
}

void EquationEditor::setCompletionWords(const QStringList &words)
{
    m_words = words;
    rebuildCompletionModel();
}

void EquationEditor::setDocument(const qds::core::Document &document)
{
    m_highlighter->setDocument(document);
    rebuildCompletionModel();
}

void EquationEditor::setLineNumbersVisible(bool visible)
{
    m_lineNumbersVisible = visible;
    m_lineNumberArea->setVisible(visible);
    updateLineNumberWidth();
}

void EquationEditor::setReturnInsertsNewline(bool enabled)
{
    m_returnInsertsNewline = enabled;
    setTabChangesFocus(!enabled);
}

void EquationEditor::insertCompletion(const QString &completion)
{
    QTextCursor cursor = textCursor();
    const int end = cursor.position();
    if (m_completionStart >= 0 && m_completionStart <= cursor.positionInBlock()) {
        cursor.setPosition(cursor.block().position() + m_completionStart);
        cursor.setPosition(end, QTextCursor::KeepAnchor);
    } else {
        cursor.movePosition(QTextCursor::StartOfWord, QTextCursor::KeepAnchor);
    }
    cursor.insertText(completion);
    setTextCursor(cursor);
    m_completionStart = -1;
    m_completer->popup()->hide();
}

void EquationEditor::rebuildCompletionModel()
{
    QStringList completions = qds::core::builtinFunctionNames();
    for (const QString &word : m_words)
        completions.push_back(qds::core::quoteUserIdentifierIfNeeded(word));
    completions.removeDuplicates();
    std::sort(completions.begin(), completions.end(), [](const QString &left, const QString &right) {
        return QString::localeAwareCompare(left, right) < 0;
    });
    auto *model = new QStandardItemModel(m_completer);
    for (const QString &completion : completions) {
        auto *item = new QStandardItem(completion);
        const QColor color = m_highlighter->symbolColor(completion);
        if (color.isValid())
            item->setForeground(color);
        model->appendRow(item);
    }
    m_completer->setModel(model);
}

void EquationEditor::focusOutEvent(QFocusEvent *event)
{
    QPlainTextEdit::focusOutEvent(event);
    if (!m_completer->popup()->isVisible())
        emit editingFinished();
}

void EquationEditor::keyPressEvent(QKeyEvent *event)
{
    if (isReadOnly()) {
        QPlainTextEdit::keyPressEvent(event);
        return;
    }
    if (m_completer->popup()->isVisible() && event->key() == Qt::Key_Escape) {
        m_completer->popup()->hide();
        event->accept();
        return;
    }
    if (m_completer->popup()->isVisible() && (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter
            || event->key() == Qt::Key_Tab)) {
        QModelIndex completion = m_completer->popup()->currentIndex();
        if (!completion.isValid() && m_completer->completionModel()->rowCount() > 0)
            completion = m_completer->completionModel()->index(0, 0);
        if (completion.isValid())
            insertCompletion(completion.data().toString());
        m_completer->popup()->hide();
        event->accept();
        return;
    }
    if (!m_returnInsertsNewline && (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)) {
        emit editingFinished();
        event->accept();
        return;
    }
    QPlainTextEdit::keyPressEvent(event);
    complete();
}

void EquationEditor::complete()
{
    if (textCursor().position() == 0) {
        m_completer->popup()->hide();
        return;
    }
    const QString before = textCursor().block().text().left(textCursor().positionInBlock());
    const int start = completionStart(before);
    const QString word = before.mid(start);
    m_completionStart = start;
    m_completer->setCompletionPrefix(word);
    if (word.isEmpty()) {
        m_completer->popup()->hide();
        return;
    }
    const QRect cursor = cursorRect();
    m_completer->popup()->setFixedWidth(qMax(160, m_completer->popup()->sizeHintForColumn(0) + 20));
    m_completer->complete(QRect(cursor.bottomLeft(), QSize(160, 20)));
    if (m_completer->completionModel()->rowCount() > 0)
        m_completer->popup()->setCurrentIndex(m_completer->completionModel()->index(0, 0));
}

int EquationEditor::lineNumberAreaWidth() const
{
    if (!m_lineNumbersVisible)
        return 0;
    const int digits = qMax(1, QString::number(document()->blockCount()).size());
    return fontMetrics().horizontalAdvance(QChar('9')) * digits + 16;
}

void EquationEditor::paintLineNumbers(QPaintEvent *event)
{
    QPainter painter(m_lineNumberArea);
    painter.fillRect(event->rect(), palette().alternateBase());
    painter.setPen(palette().text().color());
    QTextBlock block = firstVisibleBlock();
    int blockNumber = block.blockNumber();
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    int bottom = top + qRound(blockBoundingRect(block).height());
    while (block.isValid() && top <= event->rect().bottom()) {
        if (block.isVisible() && bottom >= event->rect().top()) {
            painter.drawText(0, top, m_lineNumberArea->width() - 6, fontMetrics().height(),
                Qt::AlignRight, QString::number(blockNumber + 1));
        }
        block = block.next();
        top = bottom;
        bottom = top + qRound(blockBoundingRect(block).height());
        ++blockNumber;
    }
}

void EquationEditor::updateLineNumberWidth()
{
    setViewportMargins(lineNumberAreaWidth(), 0, 0, 0);
}

void EquationEditor::resizeEvent(QResizeEvent *event)
{
    QPlainTextEdit::resizeEvent(event);
    if (m_lineNumbersVisible) {
        const QRect content = contentsRect();
        m_lineNumberArea->setGeometry(QRect(content.left(), content.top(),
            lineNumberAreaWidth(), content.height()));
    }
}
