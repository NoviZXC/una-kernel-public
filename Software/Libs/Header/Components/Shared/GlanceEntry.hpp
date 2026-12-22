/**
 ******************************************************************************
 * @file    GlanceEntry.hpp
 * @brief   Compact, shared, immutable glance data for the Glances screen
 ******************************************************************************
 *
 * One glance as the Glances screen draws it is a GlanceEntry: a 32-byte
 * header (on the watch) followed by exactly the controls the glance uses.
 * Its images are in a GlancePixels it points at. A list is a GlanceList: a
 * header and one pointer per glance.
 *
 * Built once, then shared, never copied: the app instance, the kernel's cache
 * of each glance's last values, every list and the GUI hold pointers to the
 * same entry. Each is one block from the heap, taken without throwing, with
 * its own reference count, because a std::shared_ptr would take a second
 * block for its count with a throwing new, and a failed allocation must not
 * reset the watch.
 *
 * Immutable once published: a GlanceRef only ever gives const access, and
 * every block is filled in before the first GlanceRef to it exists. Each
 * hand-over between threads (an app instance's mutex, the Backend to GUI
 * queue's mutex) is a release on one side and an acquire on the other, so a
 * thread that receives a GlanceRef sees the block as it was filled in. The
 * count itself is atomic: increments relaxed (a holder already exists), the
 * last decrement acquire-release, so the block is freed only after every
 * other holder's last use of it.
 */

#ifndef APP_GLANCE_ENTRY_HPP
#define APP_GLANCE_ENTRY_HPP

#include "AppTypes.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <new>
#include <utility>

namespace App {

/// Where every glance block comes from. Never throws: null on failure.
namespace GlanceAlloc {

using AllocateFn = void *(*)(size_t bytes);
using ReleaseFn = void (*)(void *p);

/// Host tests only: replace the heap, to make an allocation fail and to
/// count what is still held. Null means the heap.
inline AllocateFn gAllocateHook = nullptr;
inline ReleaseFn gReleaseHook = nullptr;

inline void *Allocate(size_t bytes)
{
    if (gAllocateHook != nullptr) {
        return gAllocateHook(bytes);
    }
    return ::operator new(bytes, std::nothrow);
}

inline void Release(void *p)
{
    if (p != nullptr && gReleaseHook != nullptr) {
        gReleaseHook(p);
        return;
    }
    ::operator delete(p);
}

} // namespace GlanceAlloc

/// The reference count every glance block starts with: one, held by whoever
/// made it until it hands that to a GlanceRef.
class GlanceRefCounted {
public:
    GlanceRefCounted(const GlanceRefCounted &) = delete;
    GlanceRefCounted &operator=(const GlanceRefCounted &) = delete;

    /// Holders now. For tests and logs: another thread may change it.
    uint32_t refs() const { return mRefs.load(std::memory_order_relaxed); }

protected:
    GlanceRefCounted() = default;
    ~GlanceRefCounted() = default;

private:
    template<class T> friend class GlanceRef;

    void addRef() const { mRefs.fetch_add(1, std::memory_order_relaxed); }

    /// True for the last holder, which then frees the block.
    bool releaseRef() const { return mRefs.fetch_sub(1, std::memory_order_acq_rel) == 1; }

    mutable std::atomic<uint32_t> mRefs {1};
};

static_assert(std::atomic<uint32_t>::is_always_lock_free,
              "glance blocks are shared between threads by an atomic count");

/**
 * @brief   A counted pointer to a glance block, giving const access only.
 * @details Copying it adds a holder, destroying it drops one, and the last
 *          holder frees the block (T::destroy()). Moving it is free.
 */
template<class T>
class GlanceRef {
public:
    GlanceRef() = default;
    GlanceRef(std::nullptr_t) {}

    /// Takes over the one holder a block is made with.
    static GlanceRef adopt(T *p)
    {
        GlanceRef r;
        r.mP = p;
        return r;
    }

    GlanceRef(const GlanceRef &o) : mP(o.mP)
    {
        if (mP != nullptr) {
            mP->addRef();
        }
    }

    GlanceRef(GlanceRef &&o) noexcept : mP(o.mP) { o.mP = nullptr; }

    GlanceRef &operator=(const GlanceRef &o)
    {
        GlanceRef(o).swap(*this);
        return *this;
    }

    GlanceRef &operator=(GlanceRef &&o) noexcept
    {
        GlanceRef(std::move(o)).swap(*this);
        return *this;
    }

    ~GlanceRef() { reset(); }

    void reset()
    {
        if (mP != nullptr && mP->releaseRef()) {
            T::destroy(mP);
        }
        mP = nullptr;
    }

    void swap(GlanceRef &o) noexcept { std::swap(mP, o.mP); }

    const T *get() const { return mP; }
    const T *operator->() const { return mP; }
    const T &operator*() const { return *mP; }
    explicit operator bool() const { return mP != nullptr; }

    bool operator==(const GlanceRef &o) const { return mP == o.mP; }
    bool operator!=(const GlanceRef &o) const { return mP != o.mP; }

private:
    T *mP = nullptr;
};

/// Rounds @p bytes up to a multiple of @p align (a power of two).
constexpr size_t GlanceAlignUp(size_t bytes, size_t align)
{
    return (bytes + align - 1) & ~(align - 1);
}

/**
 * @brief   Copies of the pixels a glance's image controls show, one block.
 * @details A table of images, then each image's pixels (8-byte aligned).
 *          An update whose images are byte for byte the last ones shares the
 *          last block instead of copying it again.
 */
class GlancePixels : public GlanceRefCounted {
public:
    struct Image {
        uint32_t ctrlId;
        uint16_t w;
        uint16_t h;
        uint32_t offset;    ///< of its first pixel, from the block's start
    };

    uint8_t count() const { return mCount; }
    const Image &image(uint8_t i) const { return table()[i]; }

    const Image *find(uint32_t ctrlId) const
    {
        for (uint8_t i = 0; i < mCount; ++i) {
            if (table()[i].ctrlId == ctrlId) {
                return &table()[i];
            }
        }
        return nullptr;
    }

    const uint8_t *bytes(const Image &img) const
    {
        return reinterpret_cast<const uint8_t *>(this) + img.offset;
    }

    /// The whole block, header included.
    size_t blockBytes() const { return mBlockBytes; }

    /// A block for @p count images holding @p pixelBytes between them (each
    /// rounded up to 8), with its table left for the caller to fill in.
    /// Null if the heap cannot give it.
    static GlancePixels *create(uint8_t count, size_t pixelBytes)
    {
        const size_t block = PixelsOffset(count) + pixelBytes;
        void *mem = GlanceAlloc::Allocate(block);
        if (mem == nullptr) {
            return nullptr;
        }
        GlancePixels *p = new (mem) GlancePixels();
        p->mCount = count;
        p->mBlockBytes = static_cast<uint32_t>(block);
        return p;
    }

    /// Where the pixels start: after the header and the table.
    static constexpr size_t PixelsOffset(uint8_t count)
    {
        return GlanceAlignUp(sizeof(GlancePixels) + count * sizeof(Image), 8);
    }

    /// Only while it is being made, before any GlanceRef to it exists.
    Image *tableForFill() { return const_cast<Image *>(table()); }
    uint8_t *bytesForFill(const Image &img) { return reinterpret_cast<uint8_t *>(this) + img.offset; }

    static void destroy(const GlancePixels *p)
    {
        p->~GlancePixels();
        GlanceAlloc::Release(const_cast<GlancePixels *>(p));
    }

private:
    GlancePixels() = default;

    const Image *table() const
    {
        return reinterpret_cast<const Image *>(reinterpret_cast<const uint8_t *>(this) + sizeof(GlancePixels));
    }

    uint8_t mCount = 0;
    uint32_t mBlockBytes = 0;
};

using GlancePixelsRef = GlanceRef<GlancePixels>;

/**
 * @brief   One glance as the Glances screen draws it: its name, its app, and
 *          the controls it uses, in one block.
 * @details The name is in the header (16 bytes, the app's name or the name
 *          the app gave its glance), so it lives exactly as long as the
 *          entry. An entry with no controls is a glance listed by name alone.
 *          Image controls point into @ref pixels(), which the entry holds.
 */
class GlanceEntry : public GlanceRefCounted {
public:
    uint32_t pid() const { return mPid; }
    const char *name() const { return mName; }
    uint8_t count() const { return mCount; }
    const GlanceControl_t *ctrls() const
    {
        return reinterpret_cast<const GlanceControl_t *>(reinterpret_cast<const uint8_t *>(this) + sizeof(GlanceEntry));
    }
    const GlanceControl_t &ctrl(uint8_t i) const { return ctrls()[i]; }
    const GlancePixelsRef &pixels() const { return mPixels; }

    /// The whole block, header included.
    size_t blockBytes() const { return BlockBytes(mCount); }
    static constexpr size_t BlockBytes(uint8_t count) { return sizeof(GlanceEntry) + count * sizeof(GlanceControl_t); }

    /// A block for @p count controls under @p name and @p pid, its controls
    /// left for the caller to fill in. Null if the heap cannot give it.
    static GlanceEntry *create(const char *name, uint32_t pid, uint8_t count, GlancePixelsRef pixels)
    {
        void *mem = GlanceAlloc::Allocate(BlockBytes(count));
        if (mem == nullptr) {
            return nullptr;
        }
        GlanceEntry *e = new (mem) GlanceEntry();
        e->mPid = pid;
        if (name != nullptr) {
            std::strncpy(e->mName, name, sizeof(e->mName) - 1);
        }
        e->mCount = count;
        e->mPixels = std::move(pixels);
        return e;
    }

    /// Only while it is being made, before any GlanceRef to it exists.
    GlanceControl_t *ctrlsForFill() { return const_cast<GlanceControl_t *>(ctrls()); }

    static void destroy(const GlanceEntry *e)
    {
        e->~GlanceEntry();
        GlanceAlloc::Release(const_cast<GlanceEntry *>(e));
    }

private:
    GlanceEntry() = default;
    ~GlanceEntry() = default;

    uint32_t mPid = 0;
    char mName[kNameLen] {};
    uint8_t mCount = 0;
    GlancePixelsRef mPixels;
};

static_assert(sizeof(GlanceEntry) % alignof(GlanceControl_t) == 0,
              "the controls follow the header directly");

using GlanceEntryRef = GlanceRef<GlanceEntry>;

/// A glance listed by its name alone: no controls.
inline GlanceEntryRef MakeGlanceName(const char *name, uint32_t pid)
{
    return GlanceEntryRef::adopt(GlanceEntry::create(name, pid, 0, nullptr));
}

/**
 * @brief   A glance list: one pointer per glance, in the order shown.
 * @details Made by a Builder, which fills it, may sort it, and publishes it.
 */
class GlanceList : public GlanceRefCounted {
public:
    size_t size() const { return mSize; }
    bool empty() const { return mSize == 0; }
    const GlanceEntry &operator[](size_t i) const { return *items()[i]; }
    const GlanceEntryRef &ref(size_t i) const { return items()[i]; }

    /// The whole block, header included.
    size_t blockBytes() const { return BlockBytes(mCapacity); }
    static constexpr size_t BlockBytes(uint16_t capacity) { return sizeof(GlanceList) + capacity * sizeof(GlanceEntryRef); }

    static void destroy(const GlanceList *l)
    {
        GlanceEntryRef *it = const_cast<GlanceList *>(l)->items();
        for (uint16_t i = 0; i < l->mSize; ++i) {
            it[i].~GlanceEntryRef();
        }
        l->~GlanceList();
        GlanceAlloc::Release(const_cast<GlanceList *>(l));
    }

    class Builder {
    public:
        /// Room for @p capacity glances, taken now. ok() says whether it was.
        explicit Builder(uint16_t capacity)
        {
            void *mem = GlanceAlloc::Allocate(BlockBytes(capacity));
            if (mem != nullptr) {
                mList = new (mem) GlanceList();
                mList->mCapacity = capacity;
            }
        }

        ~Builder()
        {
            if (mList != nullptr) {
                destroy(mList);
            }
        }

        Builder(const Builder &) = delete;
        Builder &operator=(const Builder &) = delete;

        bool ok() const { return mList != nullptr; }

        /// False if there is no room, or nothing to add.
        bool push(GlanceEntryRef e)
        {
            if (mList == nullptr || !e || mList->mSize >= mList->mCapacity) {
                return false;
            }
            new (&mList->items()[mList->mSize]) GlanceEntryRef(std::move(e));
            mList->mSize++;
            return true;
        }

        size_t size() const { return mList != nullptr ? mList->mSize : 0; }

        /// For sorting before it is published.
        GlanceEntryRef *begin() { return mList != nullptr ? mList->items() : nullptr; }
        GlanceEntryRef *end() { return mList != nullptr ? mList->items() + mList->mSize : nullptr; }

        /// The list, never to change again. Null if it could not be made.
        GlanceRef<GlanceList> publish()
        {
            GlanceList *l = mList;
            mList = nullptr;
            return GlanceRef<GlanceList>::adopt(l);
        }

    private:
        GlanceList *mList = nullptr;
    };

private:
    GlanceList() = default;
    ~GlanceList() = default;

    GlanceEntryRef *items()
    {
        return reinterpret_cast<GlanceEntryRef *>(reinterpret_cast<uint8_t *>(this) + sizeof(GlanceList));
    }
    const GlanceEntryRef *items() const
    {
        return reinterpret_cast<const GlanceEntryRef *>(reinterpret_cast<const uint8_t *>(this) + sizeof(GlanceList));
    }

    uint16_t mSize = 0;
    uint16_t mCapacity = 0;
};

static_assert(sizeof(GlanceList) % alignof(GlanceEntryRef) == 0,
              "the pointers follow the header directly");

using GlanceListRef = GlanceRef<GlanceList>;

} // namespace App

#endif // APP_GLANCE_ENTRY_HPP
