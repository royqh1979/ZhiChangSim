#include "ElementPropertyDialogs.h"

#include "DocumentController.h"

#include <QApplication>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFontComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QSpinBox>
#include <QVBoxLayout>

using namespace qds::core;

DisplayPropertiesDialog::DisplayPropertiesDialog(DocumentController *controller, EntityId id, QWidget *parent)
    : QDialog(parent)
    , m_controller(controller)
    , m_id(id)
    , m_xPosition(new QDoubleSpinBox(this))
    , m_yPosition(new QDoubleSpinBox(this))
    , m_fontCombo(new QFontComboBox(this))
    , m_fontSize(new QSpinBox(this))
    , m_commentEdit(new QLineEdit(this))
    , m_loopNameEdit(new QPlainTextEdit(this))
{
    setObjectName(QStringLiteral("displayPropertiesDialog"));
    setWindowTitle(tr("Display Properties"));
    m_xPosition->setObjectName(QStringLiteral("xPosition"));
    m_yPosition->setObjectName(QStringLiteral("yPosition"));
    m_fontCombo->setObjectName(QStringLiteral("fontCombo"));
    m_fontSize->setObjectName(QStringLiteral("fontSize"));
    m_commentEdit->setObjectName(QStringLiteral("commentEdit"));
    m_loopNameEdit->setObjectName(QStringLiteral("loopNameEdit"));
    m_loopNameEdit->setMaximumHeight(72);
    for (QDoubleSpinBox *position : {m_xPosition, m_yPosition}) {
        position->setRange(-1e9, 1e9);
        position->setDecimals(3);
    }
    m_fontSize->setRange(6, 96);

    const DocumentElement *element = m_controller ? m_controller->document().find(id) : nullptr;
    if (element)
        m_kind = element->kind();
    const auto *comment = dynamic_cast<const Comment *>(element);
    const auto *loop = dynamic_cast<const LoopIdentifier *>(element);
    if (m_controller) {
        const Vec2 position = m_controller->document().view(m_controller->activeViewId()).position(id);
        m_xPosition->setValue(position.x);
        m_yPosition->setValue(position.y);
    }
    QFont font = QApplication::font();
    if (m_controller) {
        const FontStyle style = m_controller->document().view(m_controller->activeViewId()).fontStyle(id);
        if (!style.family.isEmpty())
            font.setFamily(style.family);
        if (style.pointSize > 0)
            font.setPointSize(style.pointSize);
    }
    m_fontCombo->setCurrentFont(font);
    m_fontSize->setValue(font.pointSize());
    m_commentEdit->setText(comment ? comment->content() : QString());
    m_loopNameEdit->setPlainText(loop ? loop->name() : QString());

    QFormLayout *form = new QFormLayout;
    form->addRow(tr("X"), m_xPosition);
    form->addRow(tr("Y"), m_yPosition);
    form->addRow(tr("Font"), m_fontCombo);
    form->addRow(tr("Size"), m_fontSize);
    QLabel *contentLabel = new QLabel(tr("Content"), this);
    contentLabel->setObjectName(QStringLiteral("contentLabel"));
    m_commentEdit->setVisible(comment != nullptr);
    contentLabel->setVisible(comment != nullptr);
    form->addRow(contentLabel, m_commentEdit);
    QLabel *loopNameLabel = new QLabel(tr("Name"), this);
    loopNameLabel->setObjectName(QStringLiteral("loopNameLabel"));
    m_loopNameEdit->setVisible(loop != nullptr);
    loopNameLabel->setVisible(loop != nullptr);
    form->addRow(loopNameLabel, m_loopNameEdit);
    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &DisplayPropertiesDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &DisplayPropertiesDialog::reject);
    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(buttons);
}

void DisplayPropertiesDialog::accept()
{
    if (!m_controller)
        return;
    const DocumentElement *element = m_controller->document().find(m_id);
    if (!element || element->kind() != m_kind)
        return;
    const QPointF position(m_xPosition->value(), m_yPosition->value());
    QFont font = m_fontCombo->currentFont();
    font.setPointSize(m_fontSize->value());
    const QString content = m_commentEdit->text();
    m_controller->undoStack().beginMacro(tr("Edit display properties"));
    if (element->kind() == ElementKind::Comment)
        m_controller->setCommentContent(m_id, content);
    if (const auto *loop = dynamic_cast<const LoopIdentifier *>(element))
        m_controller->setLoopIdentifier(m_id, loop->loopKind(), loop->direction(), m_loopNameEdit->toPlainText());
    m_controller->setFontStyle(m_id, font);
    m_controller->moveElements({{m_id, position}});
    m_controller->undoStack().endMacro();
    QDialog::accept();
}
