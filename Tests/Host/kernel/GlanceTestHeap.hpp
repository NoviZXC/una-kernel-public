/**
 * A heap for the glance host tests: counts the blocks App::GlanceAlloc hands
 * out and takes back, and can refuse an allocation, so a test can check that
 * a failure is survived and that nothing is left held.
 */

#ifndef GLANCE_TEST_HEAP_HPP
#define GLANCE_TEST_HEAP_HPP

#include <cstddef>
#include <new>

#include "Components/Shared/GlanceEntry.hpp"

namespace GlanceTest {

class Heap {
public:
    Heap()
    {
        sLive = 0;
        sCalls = 0;
        sFailFrom = -1;
        sFailAt = -1;
        sFailOver = 0;
        App::GlanceAlloc::gAllocateHook = &Allocate;
        App::GlanceAlloc::gReleaseHook = &Release;
    }

    ~Heap()
    {
        App::GlanceAlloc::gAllocateHook = nullptr;
        App::GlanceAlloc::gReleaseHook = nullptr;
    }

    Heap(const Heap &) = delete;
    Heap &operator=(const Heap &) = delete;

    /// Blocks handed out and not yet taken back.
    int live() const { return sLive; }
    /// Allocations asked for so far.
    int calls() const { return sCalls; }

    /// Refuse every allocation from now on.
    void failAll() { sFailFrom = sCalls; }
    /// Refuse the allocation @p n from now (0: the next one), only that one.
    void failNext(int n = 0) { sFailAt = sCalls + n; }
    /// Refuse any allocation larger than @p bytes.
    void failOver(size_t bytes) { sFailOver = bytes; }
    void succeed() { sFailFrom = -1; sFailAt = -1; sFailOver = 0; }

private:
    static void *Allocate(size_t bytes)
    {
        const int call = sCalls++;
        if ((sFailFrom >= 0 && call >= sFailFrom) || call == sFailAt ||
            (sFailOver != 0 && bytes > sFailOver)) {
            return nullptr;
        }
        void *p = ::operator new(bytes, std::nothrow);
        if (p != nullptr) {
            ++sLive;
        }
        return p;
    }

    static void Release(void *p)
    {
        --sLive;
        ::operator delete(p);
    }

    static inline int sLive = 0;
    static inline int sCalls = 0;
    static inline int sFailFrom = -1;
    static inline int sFailAt = -1;
    static inline size_t sFailOver = 0;
};

inline GlanceControl_t Image(uint32_t id, uint16_t w, uint16_t h, const uint8_t *buff)
{
    GlanceControl_t c {};
    c.id = id;
    c.valid = true;
    c.visible = true;
    c.type = GLANCE_TYPE_IMAGE;
    c.payload.image.size = {w, h};
    c.payload.image.buff = buff;
    return c;
}

inline GlanceControl_t Text(uint32_t id, const char *s)
{
    GlanceControl_t c {};
    c.id = id;
    c.valid = true;
    c.visible = true;
    c.type = GLANCE_TYPE_TEXT;
    std::snprintf(c.payload.text.str, sizeof(c.payload.text.str), "%s", s);
    return c;
}

} // namespace GlanceTest

#endif // GLANCE_TEST_HEAP_HPP
