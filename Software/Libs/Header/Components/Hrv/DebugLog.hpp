/**
 ******************************************************************************
 * @file    DebugLog.hpp
 * @brief   Short trace of the overnight HRV path (FSM decisions, optical
 *          mode changes, window results), kept in RAM and copied to
 *          DailyHealth/hrv_debug.txt by the DailyHealth worker.
 *
 *          TEST BUILD ONLY: the kernel has no log on the file system, and
 *          a failed night left no trace of why no window was booked.
 ******************************************************************************
 */

#ifndef HRV_DEBUG_LOG_HPP
#define HRV_DEBUG_LOG_HPP

#include <cstddef>
#include <cstdint>

namespace Hrv
{

/// Append one line (printf-style). Safe from any thread; never blocks.
void dbg(const char* fmt, ...) __attribute__((format(printf, 1, 2)));

/**
 * @brief   Copy the lines written since the previous call into @p out,
 *          each ending in '\n'. Lines overwritten before they were read
 *          are reported as one "... N lines lost" line.
 * @return  Bytes written (no terminating NUL).
 */
size_t dbgDrain(char* out, size_t cap);

} // namespace Hrv

#endif // HRV_DEBUG_LOG_HPP
