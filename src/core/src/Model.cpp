#include <core/Model.h>

#include <core/Document.h>

namespace qds::core {

ModelRange Model::elements() const
{
    return ModelRange(m_document.m_elements);
}

const ModelElement *Model::findByName(const QString &name) const
{
    return m_document.findByName(name);
}

const ModelElement *Model::findByNameKey(const QString &nameKey) const
{
    return m_document.findByNameKey(nameKey);
}

} // namespace qds::core
