#pragma once

#include <core/sensitivity/Sensitivity.h>

#include <QDialog>

#include <memory>

class QComboBox;
class QLabel;
class QPushButton;
class QTableWidget;

class SensitivityTargetDialog : public QDialog
{
    Q_OBJECT

public:
    SensitivityTargetDialog(const qds::core::Document &document,
        const QVector<qds::core::EntityId> &targets, QWidget *parent = nullptr);
    QVector<qds::core::EntityId> selectedTargets() const;
    void accept() override;

private:
    void updateRunState();

    QTableWidget *m_table;
    QPushButton *m_run;
};

class SensitivityDialog : public QDialog
{
    Q_OBJECT

public:
    explicit SensitivityDialog(QWidget *parent = nullptr);
    void start(const qds::core::Document &document, const QVector<qds::core::EntityId> &targets);
    void showResult(std::shared_ptr<const qds::core::SensitivityResult> result);
    QString reportHtml() const;
    QString reportText() const;
    QTableWidget *table() const { return m_table; }

signals:
    void cancelRequested();

protected:
    void reject() override;

private:
    const qds::core::SensitivityTargetResult *currentTarget() const;
    void rebuildTable();

    QComboBox *m_target;
    QComboBox *m_metric;
    QTableWidget *m_table;
    QLabel *m_status;
    QPushButton *m_cancel;
    std::shared_ptr<const qds::core::SensitivityResult> m_result;
    bool m_busy = false;
};
