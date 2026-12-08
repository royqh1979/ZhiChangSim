#include "LoopAnalysisDialog.h"

#include "DocumentController.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QTreeWidget>
#include <QVBoxLayout>

using namespace qds::core;

namespace {

QString elementName(const Document &document, EntityId id)
{
    const ModelElement *element = dynamic_cast<const ModelElement *>(document.find(id));
    return element ? element->displayName() : QString();
}

QString pathName(const Document &document, const QVector<EntityId> &path)
{
    QStringList names;
    for (EntityId id : path)
        names.push_back(elementName(document, id));
    if (!path.isEmpty())
        names.push_back(elementName(document, path.front()));
    return names.join(QStringLiteral(" --> "));
}

QString polaritySymbol(LoopPolarity polarity)
{
    if (polarity == LoopPolarity::Positive)
        return QStringLiteral("+");
    if (polarity == LoopPolarity::Negative)
        return QStringLiteral("-");
    return QStringLiteral("?");
}

bool hasEquations(const Document &document)
{
    for (const ModelElement &element : document.model().elements()) {
        if (!element.equation().trimmed().isEmpty())
            return true;
        if (const auto *stock = dynamic_cast<const Stock *>(&element); stock && !stock->initialEquation().trimmed().isEmpty())
            return true;
        for (const ArrayElementFormula &entry : element.elementEquations()) {
            if (!entry.equation().trimmed().isEmpty())
                return true;
        }
    }
    return false;
}

} // namespace

LoopAnalysisDialog::LoopAnalysisDialog(DocumentController *controller, EntityId root, QWidget *parent)
    : QDialog(parent)
    , m_controller(controller)
    , m_source(new QComboBox(this))
    , m_scope(new QComboBox(this))
    , m_loopLimit(new QSpinBox(this))
    , m_refresh(new QPushButton(tr("Refresh"), this))
    , m_loops(new QTreeWidget(this))
    , m_status(new QLabel(this))
{
    setObjectName(QStringLiteral("loopAnalysisDialog"));
    setWindowTitle(tr("Loop Analysis"));
    setAttribute(Qt::WA_DeleteOnClose);
    resize(720, 560);
    m_source->setObjectName(QStringLiteral("loopSource"));
    m_scope->setObjectName(QStringLiteral("loopScope"));
    m_loopLimit->setObjectName(QStringLiteral("loopLimit"));
    m_refresh->setObjectName(QStringLiteral("loopRefresh"));
    m_loops->setObjectName(QStringLiteral("loopList"));
    m_status->setObjectName(QStringLiteral("loopStatusLabel"));

    m_source->addItem(tr("Equations"), static_cast<int>(LoopAnalysisSource::Equations));
    m_source->addItem(tr("Sketch"), static_cast<int>(LoopAnalysisSource::Sketch));
    if (m_controller && !hasEquations(m_controller->document()))
        m_source->setCurrentIndex(1);
    m_scope->addItem(tr("All variables"), static_cast<qulonglong>(0));
    const ModelElement *rootElement = m_controller
        ? dynamic_cast<const ModelElement *>(m_controller->document().find(root)) : nullptr;
    if (rootElement)
        m_scope->addItem(rootElement->displayName(), static_cast<qulonglong>(rootElement->id()));
    if (rootElement)
        m_scope->setCurrentIndex(1);
    m_loopLimit->setRange(1, 200);
    m_loopLimit->setValue(50);
    m_loops->setColumnCount(2);
    m_loops->setHeaderLabels({tr("Type"), tr("Variables")});
    m_loops->setColumnWidth(0, 140);
    m_loops->setUniformRowHeights(true);

    auto *settings = new QHBoxLayout;
    settings->addWidget(new QLabel(tr("Source"), this));
    settings->addWidget(m_source);
    settings->addWidget(new QLabel(tr("Scope"), this));
    settings->addWidget(m_scope);
    settings->addWidget(new QLabel(tr("Number of loops to show:"), this));
    settings->addWidget(m_loopLimit);
    settings->addWidget(m_refresh);
    settings->addStretch();
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(settings);
    layout->addWidget(m_loops, 1);
    layout->addWidget(m_status);

    connect(m_source, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &LoopAnalysisDialog::refreshLoops);
    connect(m_scope, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &LoopAnalysisDialog::refreshLoops);
    connect(m_loopLimit, QOverload<int>::of(&QSpinBox::valueChanged), this, &LoopAnalysisDialog::refreshLoops);
    connect(m_refresh, &QPushButton::clicked, this, &LoopAnalysisDialog::refreshLoops);
    connect(m_loops, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item, int) {
        const EntityId id = item->data(1, Qt::UserRole).toULongLong();
        if (id != 0) {
            emit entityActivated(id);
            return;
        }
        const int index = item->data(0, Qt::UserRole).toInt();
        if (index >= 0 && index < m_result.loops.size())
            emit loopActivated(m_result.loops[index].path);
    });
    refreshLoops();
}

void LoopAnalysisDialog::refreshLoops()
{
    if (!m_controller)
        return;
    m_loops->clear();
    m_result = analyzeLoops(m_controller->document(), m_scope->currentData().toULongLong(), m_loopLimit->value(),
        static_cast<LoopAnalysisSource>(m_source->currentData().toInt()));
    const Document &document = m_controller->document();
    for (int index = 0; index < m_result.loops.size(); ++index) {
        const ModelLoop &loop = m_result.loops[index];
        auto *loopItem = new QTreeWidgetItem(m_loops);
        const QString type = loop.polarity == LoopPolarity::Positive ? tr("Reinforcing")
            : loop.polarity == LoopPolarity::Negative ? tr("Balancing") : tr("Unknown");
        loopItem->setText(0, type);
        loopItem->setText(1, pathName(document, loop.path));
        loopItem->setData(0, Qt::UserRole, index);
        for (const LoopLink &link : loop.links) {
            auto *linkItem = new QTreeWidgetItem(loopItem);
            linkItem->setText(0, polaritySymbol(link.polarity));
            linkItem->setText(1, elementName(document, link.source) + QStringLiteral(" --> ")
                + elementName(document, link.target));
            linkItem->setData(1, Qt::UserRole, static_cast<qulonglong>(link.source));
        }
    }
    m_loops->expandAll();
    if (m_result.loops.isEmpty()) {
        m_status->setText(m_source->currentData().toInt() == static_cast<int>(LoopAnalysisSource::Sketch)
            ? tr("No loops found in the sketch.") : tr("No loops found in the equations."));
    } else if (m_result.truncated) {
        m_status->setText(tr("Result limit reached; showing the first %1 loops. %2 loops were checked.")
            .arg(m_result.loops.size()).arg(m_result.enumeratedLoops));
    } else {
        m_status->clear();
    }
    m_status->setVisible(!m_status->text().isEmpty());
}
