#pragma once

#include <cstdint>
#include <cstddef>
#include <concepts>

template<typename T>
concept HasNext = requires(T t) {
    { t.next } -> std::convertible_to<uint32_t>;
};

template<typename T, size_t SIZE>
requires HasNext<T>
class MemoryPool {

    static_assert(SIZE > 0,         "SIZE must be > 0");
    static_assert(SIZE <= (1u << 24), "SIZE too large for uint32_t index");

public:
    using Index = uint32_t;
    static constexpr Index INVALID_INDEX = ::INVALID_INDEX;

private:
    Index  m_free_head{INVALID_INDEX};    
    
    T* m_slab{nullptr};         
    size_t m_active_count{0}; 

public:

    MemoryPool() : 
        m_free_head(0),
        m_slab(new T[SIZE]),
        m_active_count(0)
    {
        _initFreeStack();
    }

    MemoryPool(const MemoryPool&)            = delete;
    MemoryPool& operator=(const MemoryPool&) = delete;

    MemoryPool(MemoryPool&& other) noexcept :
        m_free_head(other.m_free_head),
        m_slab(other.m_slab),
        m_active_count(other.m_active_count)
    {
        other.m_slab = nullptr;
        other.m_free_head = INVALID_INDEX;
        other.m_active_count = 0;
    }
    MemoryPool& operator=(MemoryPool&& other) noexcept{
        if(&other == this) return *this;

        delete[] m_slab;
        
        m_slab = other.m_slab;
        m_free_head = other.m_free_head;
        m_active_count = other.m_active_count;

        other.m_slab = nullptr;
        other.m_free_head = INVALID_INDEX;
        other.m_active_count = 0;

        return *this;
    }

    [[nodiscard]] FORCE_INLINE Index alloc() {
        if(m_free_head == INVALID_INDEX) [[unlikely]] {
            return INVALID_INDEX;
        }
        Index slot = m_free_head;
        m_free_head = m_slab[slot].next;
        m_active_count++;
        return slot;
    }

    FORCE_INLINE void free(Index index) noexcept {
        m_slab[index].next = m_free_head;
        m_free_head = index;
        m_active_count--;
    }

    [[nodiscard]] FORCE_INLINE T& operator[](Index index) noexcept {
        return m_slab[index];
    }

    [[nodiscard]] FORCE_INLINE const T& operator[](Index index) const noexcept {
        return m_slab[index];
    }

    void reset() noexcept {
        m_free_head = 0;
        m_active_count = 0;
        _initFreeStack();
    }

    ~MemoryPool() noexcept {
        delete[] m_slab;
    }

    // Number of currently live (allocated) slots.
    [[nodiscard]] FORCE_INLINE size_t active() const noexcept { 
        return m_active_count; 
    }

private:
    void _initFreeStack() noexcept {
        for (Index i = 0; i < SIZE - 1; ++i)
            m_slab[i].next = static_cast<Index>(i + 1);
        m_slab[SIZE - 1].next = INVALID_INDEX;
    }
};