#pragma once

#include <QColor>
#include <QHash>
#include <QPlainTextEdit>
#include <QSyntaxHighlighter>
#include <QRegularExpression>

namespace qds::core {
class Document;
}

class QCompleter;

class EquationHighlighter : public QSyntaxHighlighter
{
public:
    explicit EquationHighlighter(QTextDocument *document);
    void setDocument(const qds::core::Document &document);
    QColor symbolColor(const QString &name) const;

protected:
    void highlightBlock(const QString &text) override;

private:
    struct SymbolPattern {
        QRegularExpression expression;
        QColor color;
    };

    void rebuildPatterns();

    QVector<QPair<QString, QColor>> m_symbolNames;
    QHash<QString, QColor> m_symbolColors;
    QVector<SymbolPattern> m_patterns;
};

class EquationEditor : public QPlainTextEdit
{
    Q_OBJECT

public:
    explicit EquationEditor(QWidget *parent = nullptr);
    QSize minimumSizeHint() const override;
    QString text() const;
    void setText(const QString &text);
    void setCompletionWords(const QStringList &words);
    void setDocument(const qds::core::Document &document);
    void setLineNumbersVisible(bool visible);
    void setReturnInsertsNewline(bool enabled);

signals:
    void editingFinished();

protected:
    void focusOutEvent(QFocusEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    void complete();
    void insertCompletion(const QString &completion);
    void rebuildCompletionModel();
    int lineNumberAreaWidth() const;
    void paintLineNumbers(QPaintEvent *event);
    void updateLineNumberWidth();

    QCompleter *m_completer;
    EquationHighlighter *m_highlighter;
    QStringList m_words;
    QWidget *m_lineNumberArea = nullptr;
    bool m_lineNumbersVisible = false;
    bool m_returnInsertsNewline = false;
    int m_completionStart = -1;

    friend class LineNumberArea;
};
