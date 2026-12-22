/**
 ******************************************************************************
 * @file    GlanceCache.hpp
 * @brief   Building a glance's entry from what its app sent
 ******************************************************************************
 */

#ifndef APP_GLANCE_CACHE_HPP
#define APP_GLANCE_CACHE_HPP

#include <cstdint>
#include <cstring>

// Relative to this file: the simulator's include paths do not reach Shared/.
#include "../Shared/GlanceEntry.hpp"

namespace App {

/// The largest image a glance can hold: its whole 240 x 60 area, one byte a
/// pixel (ABGR2222). Anything claiming more is not an image this screen can
/// show, and copying it would read past whatever the app pointed at.
constexpr uint32_t kGlanceImageMaxBytes = 240U * 60U;

/// What MakeGlanceEntry() had to give up, for the caller to log.
struct GlanceBuildReport {
    bool entryFailed = false;     ///< no entry: the heap could not give one
    bool imagesFailed = false;    ///< made without its images: no room for them
    uint8_t imagesDropped = 0;    ///< images with no pixels or too large
    bool pixelsShared = false;    ///< the images are the last update's, shared
};

namespace detail {

inline bool GlanceImageUsable(const GlanceControl_t &c)
{
    const uint32_t bytes = static_cast<uint32_t>(c.payload.image.size.w) * c.payload.image.size.h;
    return c.payload.image.buff != nullptr && bytes != 0 && bytes <= kGlanceImageMaxBytes;
}

inline size_t GlanceImageBytes(const GlanceControl_t &c)
{
    return static_cast<size_t>(c.payload.image.size.w) * c.payload.image.size.h;
}

} // namespace detail

/**
 * @brief   Make a glance's entry from the controls its app sent.
 * @details Takes at most kGlanceControlsMax controls, and only those it can
 *          keep: an image with no pixels, or larger than the glance's area,
 *          is dropped rather than left pointing into the app. The images are
 *          copied, because the app's own are in its memory, gone once it
 *          exits, and an entry outlives it (the GUI's kept list, the kernel's
 *          cache): unless every image is byte for byte one in @p previous,
 *          which for a glance whose icon does not change is every update
 *          after the first, and then @p previous is shared.
 *
 *          Reads the memory the image controls point at, so it must run
 *          while the app that sent them is loaded.
 *
 *          Never throws. If the images cannot be copied the entry is made
 *          without them; if the entry cannot be made it returns null, and
 *          the caller keeps what it had.
 * @param   previous: the pixels of this glance's last entry, or null.
 */
inline GlanceEntryRef MakeGlanceEntry(const char *name, uint32_t pid,
                                      const GlanceControl_t *ctrls, uint32_t n,
                                      const GlancePixelsRef &previous,
                                      GlanceBuildReport *report = nullptr)
{
    GlanceBuildReport r;
    if (n > kGlanceControlsMax) {
        n = kGlanceControlsMax;
    }

    // Which controls to keep, and what their images need.
    bool keep[kGlanceControlsMax] = {};
    uint8_t kept = 0;
    uint8_t images = 0;
    size_t pixelBytes = 0;
    for (uint32_t i = 0; i < n; ++i) {
        const GlanceControl_t &c = ctrls[i];
        if (c.type == GLANCE_TYPE_IMAGE) {
            if (!detail::GlanceImageUsable(c)) {
                r.imagesDropped++;
                continue;
            }
            images++;
            pixelBytes += GlanceAlignUp(detail::GlanceImageBytes(c), 8);
        }
        keep[i] = true;
        kept++;
    }

    // The same images as last time, byte for byte: share those copies.
    GlancePixelsRef pixels;
    if (images > 0) {
        bool same = previous && previous->count() == images;
        for (uint32_t i = 0; same && i < n; ++i) {
            const GlanceControl_t &c = ctrls[i];
            if (!keep[i] || c.type != GLANCE_TYPE_IMAGE) {
                continue;
            }
            const GlancePixels::Image *img = previous->find(c.id);
            same = img != nullptr && img->w == c.payload.image.size.w &&
                   img->h == c.payload.image.size.h &&
                   std::memcmp(previous->bytes(*img), c.payload.image.buff, detail::GlanceImageBytes(c)) == 0;
        }

        if (same) {
            pixels = previous;
            r.pixelsShared = true;
        } else if (GlancePixels *fresh = GlancePixels::create(images, pixelBytes)) {
            GlancePixels::Image *table = fresh->tableForFill();
            size_t offset = GlancePixels::PixelsOffset(images);
            uint8_t k = 0;
            for (uint32_t i = 0; i < n; ++i) {
                const GlanceControl_t &c = ctrls[i];
                if (!keep[i] || c.type != GLANCE_TYPE_IMAGE) {
                    continue;
                }
                GlancePixels::Image &img = table[k++];
                img.ctrlId = c.id;
                img.w = c.payload.image.size.w;
                img.h = c.payload.image.size.h;
                img.offset = static_cast<uint32_t>(offset);
                std::memcpy(fresh->bytesForFill(img), c.payload.image.buff, detail::GlanceImageBytes(c));
                offset += GlanceAlignUp(detail::GlanceImageBytes(c), 8);
            }
            pixels = GlancePixelsRef::adopt(fresh);
        } else {
            // No room for the images: the glance without them.
            r.imagesFailed = true;
            for (uint32_t i = 0; i < n; ++i) {
                if (keep[i] && ctrls[i].type == GLANCE_TYPE_IMAGE) {
                    keep[i] = false;
                    kept--;
                }
            }
        }
    }

    GlanceEntry *e = GlanceEntry::create(name, pid, kept, pixels);
    if (e == nullptr) {
        r.entryFailed = true;
        if (report != nullptr) {
            *report = r;
        }
        return nullptr;
    }

    // The controls, each image pointing at its copy.
    GlanceControl_t *out = e->ctrlsForFill();
    uint8_t k = 0;
    for (uint32_t i = 0; i < n; ++i) {
        if (!keep[i]) {
            continue;
        }
        out[k] = ctrls[i];
        if (out[k].type == GLANCE_TYPE_IMAGE) {
            out[k].payload.image.buff = pixels->bytes(*pixels->find(out[k].id));
        }
        ++k;
    }

    if (report != nullptr) {
        *report = r;
    }
    return GlanceEntryRef::adopt(e);
}

} // namespace App

#endif // APP_GLANCE_CACHE_HPP
