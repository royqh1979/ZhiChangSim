#include "CausalAnalysisDialog.h"

#include "CausalGraphView.h"
#include "DocumentController.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QFileDialog>
#include <QGraphicsRectItem>
#include <QGraphicsScene>
#include <QGraphicsSceneMouseEvent>
#include <QGraphicsTextItem>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QPainter>
#include <QSpinBox>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <limits>

using namespace qds::core;

namespace {

constexpr double levelDistance = 220.0;
constexpr double verticalDistance = 64.0;

QPointF boundaryPoint(const QGraphicsRectItem *item, const QPointF &direction)
{
    const double xScale = std::abs(direction.x()) > 1e-9 ? (item->rect().width() / 2.0 + 4.0) / std::abs(direction.x())
        : std::numeric_limits<double>::max();
    const double yScale = std::abs(direction.y()) > 1e-9 ? (item->rect().height() / 2.0 + 4.0) / std::abs(direction.y())
        : std::numeric_limits<double>::max();
    return item->pos() + direction * std::min(xScale, yScale);
}

void addArrow(QGraphicsScene *scene, const QGraphicsRectItem *source, const QGraphicsRectItem *target)
{
    const QPointF delta = target->pos() - source->pos();
    const double length = std::sqrt(QPointF::dotProduct(delta, delta));
    if (length < 1e-9)
        return;
    const QPointF unit = delta / length;
    const QPointF start = boundaryPoint(source, unit);
    const QPointF end = boundaryPoint(target, -unit);
    const QColor color(37, 99, 235);
    scene->addLine(QLineF(start, end), QPen(color, 1.8));
    const QPointF normal(-unit.y(), unit.x());
    const QPolygonF head({end, end - unit * 12.0 + normal * 5.0, end - unit * 12.0 - normal * 5.0});
    scene->addPolygon(head, QPen(color, 1.0), QBrush(color));
}

} // namespace

CausalAnalysisDialog::CausalAnalysisDialog(DocumentController *controller, Mode mode, EntityId root, QWidget *parent)
    : QDialog(parent)
    , m_controller(controller)
    , m_root(root)
    , m_graphScene(new QGraphicsScene(this))
    , m_graphView(new CausalGraphView(this))
    , m_causesDepth(new QSpinBox(this))
    , m_usesDepth(new QSpinBox(this))
{
    setObjectName(QStringLiteral("causalAnalysisDialog"));
    setWindowTitle(tr("Causal Analysis"));
    setAttribute(Qt::WA_DeleteOnClose);
    resize(800, 600);
    m_graphScene->setObjectName(QStringLiteral("causalGraphScene"));
    m_graphView->setObjectName(QStringLiteral("causalGraphView"));
    m_graphView->setScene(m_graphScene);
    m_causesDepth->setObjectName(QStringLiteral("causesDepth"));
    m_usesDepth->setObjectName(QStringLiteral("usesDepth"));
    m_causesDepth->setRange(0, 16);
    m_usesDepth->setRange(0, 16);
    m_causesDepth->setValue(mode == Mode::Causes ? 2 : 0);
    m_usesDepth->setValue(mode == Mode::Uses ? 2 : 0);

    auto *controls = new QHBoxLayout;
    auto *fitButton = new QCheckBox(tr("Fit to window"), this);
    fitButton->setObjectName(QStringLiteral("fitGraphCheckBox"));
    fitButton->setChecked(true);
    auto *copyButton = new QToolButton(this);
    copyButton->setObjectName(QStringLiteral("copyGraphButton"));
    copyButton->setIcon(QIcon(QStringLiteral(":/icons/copy.svg")));
    copyButton->setToolTip(tr("Copy"));
    auto *saveButton = new QToolButton(this);
    saveButton->setObjectName(QStringLiteral("saveGraphButton"));
    saveButton->setIcon(QIcon(QStringLiteral(":/icons/save.svg")));
    saveButton->setToolTip(tr("Save PNG..."));
    controls->addWidget(copyButton);
    controls->addWidget(saveButton);
    controls->addWidget(fitButton);
    controls->addWidget(new QLabel(tr("Causes Tree: Depth"), this));
    controls->addWidget(m_causesDepth);
    controls->addWidget(new QLabel(tr("Uses Tree: Depth"), this));
    controls->addWidget(m_usesDepth);
    controls->addStretch();
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(controls);
    layout->addWidget(m_graphView, 1);

    connect(m_causesDepth, QOverload<int>::of(&QSpinBox::valueChanged), this, &CausalAnalysisDialog::rebuildGraph);
    connect(m_usesDepth, QOverload<int>::of(&QSpinBox::valueChanged), this, &CausalAnalysisDialog::rebuildGraph);
    connect(fitButton, &QCheckBox::toggled, m_graphView, &CausalGraphView::setFitToWindowEnabled);
    connect(copyButton, &QToolButton::clicked, this, &CausalAnalysisDialog::copyGraph);
    connect(saveButton, &QToolButton::clicked, this, [this]() {
        const QString fileName = QFileDialog::getSaveFileName(this, tr("Save Causal Graph"), tr("causal-analysis.png"),
            tr("PNG Images (*.png)"));
        if (!fileName.isEmpty())
            saveGraph(fileName);
    });
    connect(m_graphScene, &QGraphicsScene::sceneRectChanged, this, [this]() {
        if (m_graphView->fitToWindowEnabled())
            m_graphView->fitToWindow();
    });
    m_graphScene->installEventFilter(this);
    rebuildGraph();
    QTimer::singleShot(0, m_graphView, &CausalGraphView::fitToWindow);
}

bool CausalAnalysisDialog::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_graphScene && event->type() == QEvent::GraphicsSceneMouseDoubleClick) {
        const auto *mouse = static_cast<QGraphicsSceneMouseEvent *>(event);
        const QGraphicsItem *item = m_graphScene->itemAt(mouse->scenePos(), QTransform());
        while (item && item->data(0).isNull())
            item = item->parentItem();
        if (item)
            activateItem(item->data(0).toULongLong());
        return true;
    }
    return QDialog::eventFilter(watched, event);
}

void CausalAnalysisDialog::rebuildGraph()
{
    if (!m_controller)
        return;
    m_graphScene->clear();
    if (m_controller->document().find(m_root)) {
        QGraphicsRectItem *root = addNode(m_root, QPointF(), false);
        const CausalNode causes = causalTree(m_controller->document(), m_root, CausalDirection::Causes, m_causesDepth->value());
        const CausalNode uses = causalTree(m_controller->document(), m_root, CausalDirection::Uses, m_usesDepth->value());
        double causesHeight = 0.0;
        for (const CausalNode &child : causes.children)
            causesHeight += treeHeight(child);
        double causesTop = -causesHeight / 2.0;
        for (const CausalNode &child : causes.children)
            causesTop = layoutTree(child, root, -1, 1, causesTop);
        double usesHeight = 0.0;
        for (const CausalNode &child : uses.children)
            usesHeight += treeHeight(child);
        double usesTop = -usesHeight / 2.0;
        for (const CausalNode &child : uses.children)
            usesTop = layoutTree(child, root, 1, 1, usesTop);
    }
    m_graphScene->setSceneRect(m_graphScene->itemsBoundingRect().adjusted(-50.0, -50.0, 50.0, 50.0));
}

double CausalAnalysisDialog::treeHeight(const CausalNode &node) const
{
    if (node.children.isEmpty())
        return verticalDistance;
    double height = 0.0;
    for (const CausalNode &child : node.children)
        height += treeHeight(child);
    return height;
}

double CausalAnalysisDialog::layoutTree(const CausalNode &node, QGraphicsRectItem *parent,
    int direction, int depth, double top)
{
    const double height = treeHeight(node);
    const double centerY = top + height / 2.0;
    QGraphicsRectItem *item = addNode(node.id, QPointF(direction * depth * levelDistance, centerY), node.cycle);
    if (direction < 0)
        addArrow(m_graphScene, item, parent);
    else
        addArrow(m_graphScene, parent, item);
    double childTop = top;
    for (const CausalNode &child : node.children)
        childTop = layoutTree(child, item, direction, depth + 1, childTop);
    return top + height;
}

QGraphicsRectItem *CausalAnalysisDialog::addNode(EntityId id, const QPointF &center, bool cycle)
{
    const auto *element = static_cast<const ModelElement *>(m_controller->document().find(id));
    const QString name = element->displayName() + (cycle ? tr(" (cycle)") : QString());
    const QFontMetricsF metrics(font());
    const double width = qMax(24.0, metrics.horizontalAdvance(name) + 12.0);
    const double height = qMax(24.0, metrics.height() + 12.0);
    auto *item = m_graphScene->addRect(QRectF(-width / 2.0, -height / 2.0, width, height),
        QPen(Qt::NoPen), QBrush(Qt::NoBrush));
    item->setPos(center);
    item->setData(0, static_cast<qulonglong>(id));
    item->setData(1, QStringLiteral("causalNode"));
    item->setZValue(1.0);
    item->setToolTip(element->displayName());
    auto *text = new QGraphicsTextItem(item);
    text->setPlainText(name);
    text->setPos(-width / 2.0 + 6.0, -height / 2.0 + (height - metrics.height()) / 2.0);
    return item;
}

QImage CausalAnalysisDialog::graphImage() const
{
    const QRectF bounds = m_graphScene->sceneRect();
    QImage image(qMax(1, static_cast<int>(std::ceil(bounds.width()))),
        qMax(1, static_cast<int>(std::ceil(bounds.height()))), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::white);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    m_graphScene->render(&painter, QRectF(QPointF(), bounds.size()), bounds);
    painter.end();
    return image;
}

bool CausalAnalysisDialog::saveGraph(const QString &fileName) const
{
    return !fileName.isEmpty() && graphImage().save(fileName, "PNG");
}

void CausalAnalysisDialog::copyGraph() const
{
    QApplication::clipboard()->setImage(graphImage());
}

void CausalAnalysisDialog::fitGraph()
{
    m_graphView->fitToWindow();
}

void CausalAnalysisDialog::activateItem(EntityId id)
{
    if (id != 0)
        emit entityActivated(id);
}
