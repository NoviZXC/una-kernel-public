/**
 ******************************************************************************
 * @file    NotificationVibration.hpp
 * @brief   How strongly the watch vibrates for phone notifications and calls.
 ******************************************************************************
 * The user picks a level from 1 (gentlest) to 5 (strongest) in
 * Settings > Vibration. Level 5 is the default and plays the same effect the
 * watch always used, so nothing changes for anyone who leaves it alone.
 *
 * Levels 1-4 play the haptic driver's library buzz, scaled with the driver's
 * library gain where the library has no effect at the strength wanted. The
 * watch's motor feels much the same from about 60 % up, so the steps are
 * spread over the range below that.
 ******************************************************************************
 */

#ifndef __NOTIFICATION_VIBRATION_HPP
#define __NOTIFICATION_VIBRATION_HPP

#include <cstdint>
#include <string_view>

#if !defined(SIMULATOR)
#include "IVibro.hpp"
#else // defined(SIMULATOR)
#include "../../Interfaces/Components/IVibro.hpp"
#endif // defined(SIMULATOR)

namespace NotificationVibration {

constexpr uint8_t kMinLevel     = 1;
constexpr uint8_t kMaxLevel     = 5;
constexpr uint8_t kDefaultLevel = kMaxLevel;   ///< The original vibration

/// What one level plays.
struct Step {
    uint8_t effect;     ///< Library effect (Interface::IVibro::Effect)
    uint8_t gain;       ///< Library gain, percent: 100, 75, 50 or 25
    uint8_t percent;    ///< Resulting strength, roughly, for reference
};

/// Levels 1-4 (level 5 is the original effect). Chosen by trying candidates
/// on a watch: 20, 30, 40, 50 and 60 % each felt different; 60 % and up felt
/// like the original; a full-strength buzz at 25 % gain was not felt at all,
/// so 25 % gain is not used.
constexpr Step kSteps[kMaxLevel - 1] = {
    {Interface::IVibro::BUZZ_5_20,  100, 20},   // level 1
    {Interface::IVibro::BUZZ_4_40,   75, 30},   // level 2
    {Interface::IVibro::BUZZ_4_40,  100, 40},   // level 3
    {Interface::IVibro::BUZZ_1_100,  50, 50},   // level 4
};

/// Bring a stored level into range: out-of-range values (a damaged or
/// hand-edited settings file) mean the default.
constexpr uint8_t sanitize(int level)
{
    return (level < kMinLevel || level > kMaxLevel) ? kDefaultLevel
                                                    : static_cast<uint8_t>(level);
}

/// The level stored in a settings file, from the value's text exactly as
/// written. The watch writes a single digit; anything else (257, -1, 1.5,
/// 1e2, true) means the default, rather than whatever a number parser would
/// make of its leading digits.
constexpr uint8_t fromStoredText(std::string_view text)
{
    return (text.size() == 1 && text[0] >= '0' + kMinLevel && text[0] <= '0' + kMaxLevel)
            ? static_cast<uint8_t>(text[0] - '0')
            : kDefaultLevel;
}

/// The next level when the user steps through them: 1, 2, ... 5, then 1.
constexpr uint8_t next(uint8_t level)
{
    return (sanitize(level) >= kMaxLevel) ? kMinLevel
                                          : static_cast<uint8_t>(sanitize(level) + 1);
}

/**
 * @brief   Fill in the vibration for a level.
 * @param   level   1-5; out-of-range values play the default.
 * @param   notes   At least Interface::IVibro::skMaxNotes entries.
 * @param   gain    Set to the library gain to play the notes at, percent.
 * @return  How many notes were filled in.
 */
inline uint8_t pattern(uint8_t level, Interface::IVibro::Note* notes, uint8_t& gain)
{
    using V = Interface::IVibro;

    level = sanitize(level);
    for (uint8_t i = 0; i < V::skMaxNotes; ++i) {
        notes[i] = V::Note{};
    }

    if (level == kMaxLevel) {
        notes[0].effect = V::ALERT_1000MS_100;
        gain = 100;
        return 1;
    }

    const Step& step = kSteps[level - kMinLevel];
    gain = step.gain;

    // One short buzz. The aim was about 300 ms; tried on a watch against the
    // same buzz played two to four times over, once felt right.
    notes[0].effect = step.effect;
    return 1;
}

} // namespace NotificationVibration

#endif /* __NOTIFICATION_VIBRATION_HPP */
