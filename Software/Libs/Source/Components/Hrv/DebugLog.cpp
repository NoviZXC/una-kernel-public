/**
 ******************************************************************************
 * @file    DebugLog.cpp
 ******************************************************************************
 */

#include "Hrv/DebugLog.hpp"

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <ctime>

namespace Hrv
{

namespace {

constexpr size_t kLines   = 96;
constexpr size_t kLineLen = 112;

struct Slot
{
    std::atomic<uint32_t> seq{0};   // 0 = empty; else line number + 1
    char text[kLineLen];
};

Slot                  sSlots[kLines];
std::atomic<uint32_t> sNext{0};     // next line number
uint32_t              sRead = 0;    // reader-private

} // namespace

void dbg(const char* fmt, ...)
{
    const uint32_t n = sNext.fetch_add(1u);
    Slot& s = sSlots[n % kLines];
    s.seq.store(0u);

    // Local wall-clock time; "--:--" until the clock is set.
    const std::time_t utc = std::time(nullptr);
    std::tm t{};
    localtime_r(&utc, &t);
    int len;
    if (t.tm_year + 1900 >= 2024) {
        len = std::snprintf(s.text, kLineLen, "%02d-%02d %02d:%02d:%02d ",
                            t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec);
    } else {
        len = std::snprintf(s.text, kLineLen, "--:-- ");
    }
    if (len < 0 || static_cast<size_t>(len) >= kLineLen) {
        len = 0;
    }

    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(s.text + len, kLineLen - static_cast<size_t>(len), fmt, ap);
    va_end(ap);

    s.seq.store(n + 1u);
}

size_t dbgDrain(char* out, size_t cap)
{
    if (out == nullptr || cap == 0) {
        return 0;
    }
    const uint32_t end = sNext.load();
    size_t used = 0;

    if (end - sRead > kLines) {
        const int k = std::snprintf(out, cap, "... %u lines lost\n",
                                    static_cast<unsigned>(end - sRead - kLines));
        if (k > 0 && static_cast<size_t>(k) < cap) {
            used = static_cast<size_t>(k);
        }
        sRead = end - kLines;
    }

    for (; sRead != end; ++sRead) {
        const Slot& s = sSlots[sRead % kLines];
        if (s.seq.load() != sRead + 1u) {
            continue;   // being written, or already overwritten
        }
        const size_t l = strnlen(s.text, kLineLen);
        if (used + l + 1u > cap) {
            break;      // the rest goes in the next drain
        }
        std::memcpy(out + used, s.text, l);
        used += l;
        out[used++] = '\n';
    }
    return used;
}

} // namespace Hrv
