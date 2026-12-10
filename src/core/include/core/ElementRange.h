#pragma once

#include <core/Element.h>

#include <iterator>
#include <memory>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>

namespace qds::core {

class ModelElement;
class ViewElement;

template <typename T>
class ElementRange
{
    using Store = std::unordered_map<EntityId, std::unique_ptr<DocumentElement>>;
    using BaseIterator = Store::const_iterator;

    static bool matches(ElementKind kind)
    {
        if constexpr (std::is_same_v<T, DocumentElement>) {
            return true;
        } else if constexpr (std::is_same_v<T, ModelElement>) {
            return kind <= ElementKind::Lookup;
        } else {
            return kind >= ElementKind::Connector;
        }
    }

public:
    class Iterator
    {
    public:
        using iterator_category = std::forward_iterator_tag;
        using value_type = const T;
        using difference_type = std::ptrdiff_t;
        using pointer = const T *;
        using reference = const T &;

        Iterator(BaseIterator current, BaseIterator end, const std::unordered_set<EntityId> *projections)
            : m_current(current)
            , m_end(end)
            , m_projections(projections)
        {
            seek();
        }

        reference operator*() const { return static_cast<const T &>(*m_current->second); }
        pointer operator->() const { return &static_cast<const T &>(*m_current->second); }
        Iterator &operator++()
        {
            ++m_current;
            seek();
            return *this;
        }
        bool operator==(const Iterator &other) const { return m_current == other.m_current; }
        bool operator!=(const Iterator &other) const { return !(*this == other); }

    private:
        void seek()
        {
            while (m_current != m_end
                && (!matches(m_current->second->kind())
                    || (m_projections && !m_projections->count(m_current->second->id()))))
                ++m_current;
        }

        BaseIterator m_current;
        BaseIterator m_end;
        const std::unordered_set<EntityId> *m_projections = nullptr;
    };

    explicit ElementRange(const Store &elements, const std::unordered_set<EntityId> *projections = nullptr)
        : m_elements(elements)
        , m_projections(projections)
    {
    }

    Iterator begin() const { return Iterator(m_elements.begin(), m_elements.end(), m_projections); }
    Iterator end() const { return Iterator(m_elements.end(), m_elements.end(), m_projections); }
    bool empty() const { return begin() == end(); }

private:
    const Store &m_elements;
    const std::unordered_set<EntityId> *m_projections = nullptr;
};

} // namespace qds::core
