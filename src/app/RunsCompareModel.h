#pragma once

#include "SimulationController.h"

#include <core/Document.h>

#include <QAbstractTableModel>

#include <optional>

class RunsCompareModel : public QAbstractTableModel
{
    Q_OBJECT

public:
    explicit RunsCompareModel(QObject *parent = nullptr);

    void setRuns(const QVector<SimulationRun> &loadedRuns, const qds::core::Document &document,
        const SimulationController &controller);
    void clear();
    QString statusMessage() const { return m_statusMessage; }

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;

private:
    enum class RowKind {
        Literal,
        Lookup
    };

    struct Row {
        QString nameKey;
        QString displayName;
        QString unit;
        RowKind kind = RowKind::Literal;
        QVector<QString> values;
        QVector<QString> toolTips;
    };

    Row literalRow(const qds::core::ModelElement &element, const SimulationController &controller,
        const QVector<SimulationRun> &runs) const;
    Row lookupRow(const qds::core::Lookup &lookup, const SimulationController &controller,
        const QVector<SimulationRun> &runs) const;

    QVector<Row> m_rows;
    QStringList m_runNames;
    QString m_statusMessage;
};
