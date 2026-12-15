#pragma once

#include <core/Element.h>
#include <core/formula/Formula.h>

#include <QString>
#include <QVector>

#include <limits>
#include <vector>

namespace qds::core {

struct BoundaryCheck {
    bool enabled = false;
    double minimum = 0.0;
    double maximum = std::numeric_limits<double>::infinity();

    bool operator==(const BoundaryCheck &other) const
    {
        return enabled == other.enabled && minimum == other.minimum && maximum == other.maximum;
    }
    bool operator!=(const BoundaryCheck &other) const { return !(*this == other); }
};

struct ConditionalAssertionData {
    QString displayName;
    bool enabled = true;
    QString precondition;
    QVector<QString> consequences;

    bool operator==(const ConditionalAssertionData &other) const
    {
        return displayName == other.displayName && enabled == other.enabled
            && precondition == other.precondition && consequences == other.consequences;
    }
    bool operator!=(const ConditionalAssertionData &other) const { return !(*this == other); }
};

class ConditionalAssertion
{
public:
    const QString &displayName() const { return m_displayName; }
    const QString &nameKey() const { return m_nameKey; }
    bool enabled() const { return m_enabled; }
    const Formula &precondition() const { return m_precondition; }
    const std::vector<Formula> &consequences() const { return m_consequences; }
    ConditionalAssertionData data() const;

private:
    friend class Document;
    ConditionalAssertion(QString displayName, QString nameKey, bool enabled, Formula precondition,
        std::vector<Formula> consequences);

    QString m_displayName;
    QString m_nameKey;
    bool m_enabled = true;
    Formula m_precondition;
    std::vector<Formula> m_consequences;
};

} // namespace qds::core
