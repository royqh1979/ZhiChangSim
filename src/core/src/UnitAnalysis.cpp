#include <core/UnitAnalysis.h>

#include <core/UnitCatalog.h>
#include <core/formula/Analysis.h>

#include <QMap>

#include <algorithm>
#include <cmath>

namespace qds::core {
namespace {

struct UnitValue {
    QMap<QString, int> exponents;
    bool unspecified = false;
};

class UnitParser
{
public:
    explicit UnitParser(QString text)
        : m_text(std::move(text))
    {
    }

    UnitValue parse()
    {
        UnitValue result = product();
        skipSpaces();
        if (m_position != m_text.size())
            result.unspecified = true;
        return result;
    }

private:
    UnitValue product()
    {
        UnitValue result = factor();
        while (!result.unspecified) {
            skipSpaces();
            const QChar operation = m_position < m_text.size() ? m_text[m_position] : QChar();
            if (operation != QChar('*') && operation != QChar('/'))
                break;
            ++m_position;
            const UnitValue right = factor();
            if (right.unspecified)
                return right;
            for (auto it = right.exponents.constBegin(); it != right.exponents.constEnd(); ++it)
                result.exponents[it.key()] += operation == QChar('*') ? it.value() : -it.value();
        }
        return result;
    }

    UnitValue factor()
    {
        skipSpaces();
        UnitValue result;
        if (m_position >= m_text.size())
            return unspecified();
        if (m_text[m_position] == QChar('(')) {
            ++m_position;
            result = product();
            if (m_position >= m_text.size() || m_text[m_position] != QChar(')'))
                return unspecified();
            ++m_position;
        } else {
            const int start = m_position;
            while (m_position < m_text.size()) {
                const QChar current = m_text[m_position];
                if (current == QChar('*') || current == QChar('/') || current == QChar('^')
                    || current == QChar('(') || current == QChar(')') || current.isSpace())
                    break;
                ++m_position;
            }
            const QString name = m_text.mid(start, m_position - start);
            if (name.isEmpty())
                return unspecified();
            if (name != QStringLiteral("1") && name.compare(QStringLiteral("dmnl"), Qt::CaseInsensitive) != 0)
                result.exponents = UnitCatalog::definition(name);
        }
        skipSpaces();
        if (m_position < m_text.size() && m_text[m_position] == QChar('^')) {
            ++m_position;
            bool negative = false;
            if (m_position < m_text.size() && (m_text[m_position] == QChar('-') || m_text[m_position] == QChar('+'))) {
                negative = m_text[m_position] == QChar('-');
                ++m_position;
            }
            const int start = m_position;
            while (m_position < m_text.size() && m_text[m_position].isDigit())
                ++m_position;
            if (start == m_position)
                return unspecified();
            const int exponent = m_text.mid(start, m_position - start).toInt() * (negative ? -1 : 1);
            for (auto it = result.exponents.begin(); it != result.exponents.end(); ++it)
                it.value() *= exponent;
        }
        return result;
    }

    UnitValue unspecified() const
    {
        UnitValue result;
        result.unspecified = true;
        return result;
    }

    void skipSpaces()
    {
        while (m_position < m_text.size() && m_text[m_position].isSpace())
            ++m_position;
    }

    QString m_text;
    int m_position = 0;
};

QString unitText(const UnitValue &value)
{
    if (value.unspecified)
        return QStringLiteral("unspecified");
    if (value.exponents.isEmpty())
        return QStringLiteral("dmnl");
    QStringList parts;
    for (auto it = value.exponents.constBegin(); it != value.exponents.constEnd(); ++it) {
        if (it.value() == 0)
            continue;
        parts.push_back(UnitCatalog::displayName(it.key())
            + (it.value() == 1 ? QString() : QStringLiteral("^%1").arg(it.value())));
    }
    return parts.isEmpty() ? QStringLiteral("dmnl") : parts.join('*');
}

bool sameUnits(const UnitValue &left, const UnitValue &right)
{
    auto leftIt = left.exponents.constBegin();
    auto rightIt = right.exponents.constBegin();
    while (true) {
        while (leftIt != left.exponents.constEnd() && leftIt.value() == 0)
            ++leftIt;
        while (rightIt != right.exponents.constEnd() && rightIt.value() == 0)
            ++rightIt;
        if (leftIt == left.exponents.constEnd() || rightIt == right.exponents.constEnd())
            return leftIt == left.exponents.constEnd() && rightIt == right.exponents.constEnd();
        if (leftIt.key() != rightIt.key() || leftIt.value() != rightIt.value())
            return false;
        ++leftIt;
        ++rightIt;
    }
}

UnitValue addUnits(const UnitValue &left, const UnitValue &right)
{
    if (left.unspecified)
        return right.exponents.isEmpty() ? left : right;
    if (right.unspecified)
        return left.exponents.isEmpty() ? right : left;
    UnitValue result = left;
    for (auto it = right.exponents.constBegin(); it != right.exponents.constEnd(); ++it)
        result.exponents[it.key()] += it.value();
    return result;
}

UnitValue subtractUnits(const UnitValue &left, const UnitValue &right)
{
    if (left.unspecified)
        return right.exponents.isEmpty() ? left : right;
    if (right.unspecified)
        return left.exponents.isEmpty() ? right : left;
    UnitValue result = left;
    for (auto it = right.exponents.constBegin(); it != right.exponents.constEnd(); ++it)
        result.exponents[it.key()] -= it.value();
    return result;
}

UnitValue timeUnits(const Document &document)
{
    UnitParser parser(document.simulationSettings().timeUnit());
    return parser.parse();
}

class UnitEvaluator
{
public:
    UnitEvaluator(const Document &document, QVector<ModelIssue> &issues)
        : m_document(document)
        , m_issues(issues)
        , m_time(timeUnits(document))
    {
    }

    void checkFormula(const ModelElement &element, const Formula &formula)
    {
        m_owner = element.id();
        const UnitValue actual = evaluate(formula.root());
        const UnitValue expected = declaredUnit(element);
        if (!expected.unspecified && !actual.unspecified && !sameUnits(expected, actual)) {
            addIssue(element, QStringLiteral("Unit mismatch for %1: expected %2, actual %3")
                .arg(element.displayName(), unitText(expected), unitText(actual)), QStringLiteral("unit-mismatch"), formula.root() ? formula.root()->span() : SourceSpan {});
        }
    }

    void checkFlowStock(const Flow &flow, const ModelElement &stock)
    {
        const UnitValue flowUnit = declaredUnit(flow);
        if (flowUnit.unspecified)
            return;
        const UnitValue expected = addUnits(flowUnit, m_time);
        const UnitValue stockUnit = declaredUnit(stock);
        if (!stockUnit.unspecified && !sameUnits(expected, stockUnit)) {
            addIssue(stock, QStringLiteral("Flow/stock unit mismatch for %1: expected %2, actual %3")
                .arg(stock.displayName(), unitText(expected), unitText(stockUnit)), QStringLiteral("unit-time-mismatch"), {});
        }
    }

private:
    UnitValue declaredUnit(const ModelElement &element)
    {
        const auto found = m_declared.constFind(element.id());
        if (found != m_declared.constEnd())
            return found.value();
        UnitValue result;
        const QString source = element.unit().trimmed();
        if (source.isEmpty()) {
            result.unspecified = true;
        } else {
            result = UnitParser(source).parse();
            if (result.unspecified && !m_invalidUnits.contains(element.id())) {
                m_invalidUnits.insert(element.id());
                addIssue(element, QStringLiteral("Invalid unit expression for %1: %2").arg(element.displayName(), source),
                    QStringLiteral("invalid-unit-expression"), {});
            }
        }
        m_declared.insert(element.id(), result);
        return result;
    }

    void addIssue(const ModelElement &element, const QString &message, const QString &code, SourceSpan span)
    {
        m_issues.push_back({element.nameKey(), IssueSeverity::Error, message, code, span});
    }

    void mismatch(const QString &message, SourceSpan span)
    {
        const auto *element = dynamic_cast<const ModelElement *>(m_document.find(m_owner));
        if (element)
            addIssue(*element, message, QStringLiteral("unit-mismatch"), span);
    }

    void requireDimensionless(const UnitValue &value, SourceSpan span)
    {
        if (!value.unspecified && !value.exponents.isEmpty())
            mismatch(QStringLiteral("Expected a dimensionless argument, actual %1").arg(unitText(value)), span);
    }

    void requireTime(const UnitValue &value, SourceSpan span)
    {
        if (!value.unspecified && !sameUnits(value, m_time))
            mismatch(QStringLiteral("Expected time units %1, actual %2").arg(unitText(m_time), unitText(value)), span);
    }

    UnitValue compatible(const UnitValue &left, const UnitValue &right, SourceSpan span)
    {
        if (left.unspecified)
            return right.exponents.isEmpty() ? left : right;
        if (right.unspecified)
            return left.exponents.isEmpty() ? right : left;
        if (!sameUnits(left, right)) {
            mismatch(QStringLiteral("Incompatible units %1 and %2").arg(unitText(left), unitText(right)), span);
            return { {}, true };
        }
        return left;
    }

    UnitValue evaluate(const FormulaNode *node)
    {
        if (!node)
            return { {}, true };
        switch (node->kind()) {
        case FormulaNodeKind::Number:
            return { {}, true };
        case FormulaNodeKind::Reference: {
            const auto *reference = static_cast<const ReferenceNode *>(node);
            if (reference->targetKind() == ReferenceTargetKind::Time || reference->targetKind() == ReferenceTargetKind::TimeStep
                || reference->targetKind() == ReferenceTargetKind::InitialTime || reference->targetKind() == ReferenceTargetKind::FinalTime)
                return m_time;
            if (reference->targetKind() == ReferenceTargetKind::Pi || reference->targetKind() == ReferenceTargetKind::Infinity)
                return {};
            const auto *element = dynamic_cast<const ModelElement *>(m_document.findByNameKey(reference->nameKey()));
            return element ? declaredUnit(*element) : UnitValue { {}, true };
        }
        case FormulaNodeKind::Unary: {
            const auto *unary = static_cast<const UnaryNode *>(node);
            const UnitValue value = evaluate(unary->operand());
            if (unary->op() == UnaryOperator::Not)
                requireDimensionless(value, node->span());
            return unary->op() == UnaryOperator::Not ? UnitValue {} : value;
        }
        case FormulaNodeKind::Binary: {
            const auto *binary = static_cast<const BinaryNode *>(node);
            const UnitValue left = evaluate(binary->left());
            const UnitValue right = evaluate(binary->right());
            switch (binary->op()) {
            case BinaryOperator::Add:
            case BinaryOperator::Subtract:
                return compatible(left, right, node->span());
            case BinaryOperator::Multiply:
                return addUnits(left, right);
            case BinaryOperator::Divide:
                return subtractUnits(left, right);
            case BinaryOperator::Modulo:
                return compatible(left, right, node->span());
            case BinaryOperator::Power: {
                requireDimensionless(right, binary->right()->span());
                if (left.unspecified || binary->right()->kind() != FormulaNodeKind::Number)
                    return { {}, true };
                const double exponent = static_cast<const NumberNode *>(binary->right())->value();
                if (std::floor(exponent) != exponent)
                    return { {}, true };
                UnitValue result = left;
                for (auto it = result.exponents.begin(); it != result.exponents.end(); ++it)
                    it.value() *= static_cast<int>(exponent);
                return result;
            }
            case BinaryOperator::Less:
            case BinaryOperator::LessEqual:
            case BinaryOperator::Greater:
            case BinaryOperator::GreaterEqual:
            case BinaryOperator::Equal:
            case BinaryOperator::NotEqual:
                compatible(left, right, node->span());
                return {};
            case BinaryOperator::And:
            case BinaryOperator::Or:
                requireDimensionless(left, binary->left()->span());
                requireDimensionless(right, binary->right()->span());
                return {};
            }
            return {};
        }
        case FormulaNodeKind::Call:
            return evaluateCall(*static_cast<const CallNode *>(node));
        case FormulaNodeKind::Conditional: {
            const auto *conditional = static_cast<const ConditionalNode *>(node);
            requireDimensionless(evaluate(conditional->condition()), conditional->condition()->span());
            return compatible(evaluate(conditional->thenExpression()), evaluate(conditional->elseExpression()), node->span());
        }
        case FormulaNodeKind::Subscript: {
            const auto *subscript = static_cast<const SubscriptNode *>(node);
            for (std::size_t index = 0; index < subscript->indexCount(); ++index)
                requireDimensionless(evaluate(subscript->index(index)), subscript->index(index)->span());
            return evaluate(subscript->target());
        }
        case FormulaNodeKind::Range:
            return compatible(evaluate(static_cast<const RangeNode *>(node)->begin()),
                evaluate(static_cast<const RangeNode *>(node)->end()), node->span());
        case FormulaNodeKind::ArrayLiteral: {
            const auto *literal = static_cast<const ArrayLiteralNode *>(node);
            UnitValue result { {}, true };
            for (std::size_t index = 0; index < literal->valueCount(); ++index)
                result = compatible(result, evaluate(literal->value(index)), node->span());
            return result;
        }
        case FormulaNodeKind::Wildcard:
        case FormulaNodeKind::DimensionPosition:
        case FormulaNodeKind::StringLiteral:
            return {};
        }
        return {};
    }

    UnitValue evaluateCall(const CallNode &call)
    {
        const QString &name = call.nameKey();
        if (name == QStringLiteral("sqrt")) {
            const UnitValue value = evaluate(call.argument(0));
            if (value.unspecified)
                return value;
            UnitValue result = value;
            for (auto it = result.exponents.begin(); it != result.exponents.end(); ++it) {
                if (it.value() % 2 != 0)
                    return { {}, true };
                it.value() /= 2;
            }
            return result;
        }
        if (name == QStringLiteral("power")) {
            const UnitValue base = evaluate(call.argument(0));
            const UnitValue exponent = evaluate(call.argument(1));
            requireDimensionless(exponent, call.argument(1)->span());
            if (base.unspecified || call.argument(1)->kind() != FormulaNodeKind::Number)
                return { {}, true };
            const double exponentValue = static_cast<const NumberNode *>(call.argument(1))->value();
            if (std::floor(exponentValue) != exponentValue)
                return { {}, true };
            UnitValue result = base;
            for (auto it = result.exponents.begin(); it != result.exponents.end(); ++it)
                it.value() *= static_cast<int>(exponentValue);
            return result;
        }
        if (name == QStringLiteral("if_then_else")) {
            requireDimensionless(evaluate(call.argument(0)), call.argument(0)->span());
            return compatible(evaluate(call.argument(1)), evaluate(call.argument(2)), call.span());
        }
        if (name == QStringLiteral("sample_if_true")) {
            requireDimensionless(evaluate(call.argument(1)), call.argument(1)->span());
            return evaluate(call.argument(0));
        }
        if (name == QStringLiteral("xidz") || name == QStringLiteral("zidz"))
            return compatible(evaluate(call.argument(0)), evaluate(call.argument(1)), call.span());
        if (name == QStringLiteral("abs") || name == QStringLiteral("sum") || name == QStringLiteral("mean")
            || name == QStringLiteral("median") || name == QStringLiteral("stdv") || name == QStringLiteral("min")
            || name == QStringLiteral("max") || name == QStringLiteral("vmax") || name == QStringLiteral("vmin")) {
            UnitValue result { {}, true };
            for (std::size_t index = 0; index < call.argumentCount(); ++index)
                result = compatible(result, evaluate(call.argument(index)), call.argument(index)->span());
            return result;
        }
        if (name == QStringLiteral("initial") || name == QStringLiteral("previous"))
            return evaluate(call.argument(0));
        if (name == QStringLiteral("delay") || name == QStringLiteral("delay1") || name == QStringLiteral("delay1i")
            || name == QStringLiteral("delay3") || name == QStringLiteral("delay3i") || name == QStringLiteral("delayn")
            || name == QStringLiteral("smooth") || name == QStringLiteral("smth1") || name == QStringLiteral("smth3")
            || name == QStringLiteral("smoothi") || name == QStringLiteral("smthi") || name == QStringLiteral("smooth3")
            || name == QStringLiteral("smooth3i")) {
            if (call.argumentCount() > 1)
                requireTime(evaluate(call.argument(1)), call.argument(1)->span());
            return evaluate(call.argument(0));
        }
        if (name == QStringLiteral("step") || name == QStringLiteral("pulse") || name == QStringLiteral("pulse_train")) {
            if (call.argumentCount() > 1)
                requireTime(evaluate(call.argument(1)), call.argument(1)->span());
            return {};
        }
        if (name == QStringLiteral("ramp")) {
            if (call.argumentCount() > 1)
                requireTime(evaluate(call.argument(1)), call.argument(1)->span());
            return {};
        }
        if (name == QStringLiteral("exp") || name == QStringLiteral("ln") || name == QStringLiteral("log10")
            || name == QStringLiteral("log") || name == QStringLiteral("sin") || name == QStringLiteral("cos")
            || name == QStringLiteral("tan") || name == QStringLiteral("arcsin") || name == QStringLiteral("arccos")
            || name == QStringLiteral("arctan") || name == QStringLiteral("sinh") || name == QStringLiteral("cosh")
            || name == QStringLiteral("tanh")) {
            for (std::size_t index = 0; index < call.argumentCount(); ++index)
                requireDimensionless(evaluate(call.argument(index)), call.argument(index)->span());
            return {};
        }
        return { {}, true };
    }

    const Document &m_document;
    QVector<ModelIssue> &m_issues;
    UnitValue m_time;
    EntityId m_owner = 0;
    QHash<EntityId, UnitValue> m_declared;
    QSet<EntityId> m_invalidUnits;
};

} // namespace

QVector<ModelIssue> validateUnits(const Document &document)
{
    QVector<ModelIssue> issues;
    UnitEvaluator evaluator(document, issues);
    for (const ModelElement &element : document.model().elements()) {
        if (element.kind() == ElementKind::Stock)
            evaluator.checkFormula(element, static_cast<const Stock &>(element).initialFormula());
        else {
            evaluator.checkFormula(element, element.formula());
            if (element.kind() == ElementKind::Flow) {
                const Flow &flow = static_cast<const Flow &>(element);
                for (EntityId endpoint : {flow.endpoints().from, flow.endpoints().to}) {
                    if (const auto *stock = dynamic_cast<const Stock *>(document.find(endpoint)))
                        evaluator.checkFlowStock(flow, *stock);
                }
            }
        }
        for (const ArrayElementFormula &entry : element.elementEquations())
            evaluator.checkFormula(element, entry.formula());
    }
    std::sort(issues.begin(), issues.end(), [](const ModelIssue &left, const ModelIssue &right) {
        if (left.elementNameKey != right.elementNameKey)
            return left.elementNameKey < right.elementNameKey;
        if (left.code != right.code)
            return left.code < right.code;
        if (left.span.begin != right.span.begin)
            return left.span.begin < right.span.begin;
        return left.message < right.message;
    });
    return issues;
}

} // namespace qds::core
