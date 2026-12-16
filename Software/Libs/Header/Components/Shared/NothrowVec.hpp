/**
 ******************************************************************************
 * @file    NothrowVec.hpp
 * @brief   A small vector whose growth fails by returning false, not throwing
 ******************************************************************************
 *
 * std::vector grows with a throwing new, and a failed allocation resets the
 * watch. The Glances screen's rows grow with the glance list, so
 * they use this instead: when there is no memory the caller is told, keeps
 * what it had and logs it. Blocks come from App::GlanceAlloc, so host tests
 * can make them fail.
 */

#ifndef APP_NOTHROW_VEC_HPP
#define APP_NOTHROW_VEC_HPP

#include "GlanceEntry.hpp"

#include <cstddef>
#include <new>
#include <utility>

namespace App {

template<class T>
class NothrowVec {
public:
    NothrowVec() = default;
    NothrowVec(const NothrowVec &) = delete;
    NothrowVec &operator=(const NothrowVec &) = delete;

    NothrowVec(NothrowVec &&o) noexcept { swap(o); }
    NothrowVec &operator=(NothrowVec &&o) noexcept
    {
        NothrowVec(std::move(o)).swap(*this);
        return *this;
    }

    ~NothrowVec()
    {
        clear();
        GlanceAlloc::Release(mData);
    }

    void swap(NothrowVec &o) noexcept
    {
        std::swap(mData, o.mData);
        std::swap(mSize, o.mSize);
        std::swap(mCapacity, o.mCapacity);
    }

    size_t size() const { return mSize; }
    size_t capacity() const { return mCapacity; }
    bool empty() const { return mSize == 0; }

    T &operator[](size_t i) { return mData[i]; }
    const T &operator[](size_t i) const { return mData[i]; }
    T *begin() { return mData; }
    T *end() { return mData + mSize; }
    const T *begin() const { return mData; }
    const T *end() const { return mData + mSize; }

    /// Room for @p n, all or nothing. False, and unchanged, if refused.
    bool reserve(size_t n)
    {
        if (n <= mCapacity) {
            return true;
        }
        T *fresh = static_cast<T *>(GlanceAlloc::Allocate(n * sizeof(T)));
        if (fresh == nullptr) {
            return false;
        }
        for (size_t i = 0; i < mSize; ++i) {
            new (&fresh[i]) T(std::move(mData[i]));
            mData[i].~T();
        }
        GlanceAlloc::Release(mData);
        mData = fresh;
        mCapacity = n;
        return true;
    }

    /// A new element at the end, or null if there is no room for it.
    template<class... Args>
    T *emplace_back(Args &&...args)
    {
        if (mSize == mCapacity && !reserve(mCapacity == 0 ? 4 : mCapacity * 2)) {
            return nullptr;
        }
        T *p = new (&mData[mSize]) T(std::forward<Args>(args)...);
        ++mSize;
        return p;
    }

    bool push_back(T v) { return emplace_back(std::move(v)) != nullptr; }

    /// Removes the element at @p it, keeping the order; returns the next.
    T *erase(T *it)
    {
        for (T *p = it; p + 1 < end(); ++p) {
            *p = std::move(*(p + 1));
        }
        mData[mSize - 1].~T();
        --mSize;
        return it;
    }

    void clear()
    {
        for (size_t i = 0; i < mSize; ++i) {
            mData[i].~T();
        }
        mSize = 0;
    }

private:
    T *mData = nullptr;
    size_t mSize = 0;
    size_t mCapacity = 0;
};

} // namespace App

#endif // APP_NOTHROW_VEC_HPP
