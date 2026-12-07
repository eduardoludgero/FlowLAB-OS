#include "Plot.h"

#include "Assays.h"

#include <graphics/pixel_buffer.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace celulacarga {

namespace {

constexpr uint16_t COLOR_BACKGROUND = 0x0000; // black
constexpr uint16_t COLOR_GRID       = 0x3186; // grey
constexpr uint16_t COLOR_AXIS       = 0xE71C; // light grey
constexpr uint16_t COLOR_LINE       = 0x07E0; // green

/** Space kept around the plot area for the numeric scales. */
constexpr int MARGIN_LEFT   = 92;
constexpr int MARGIN_RIGHT  = 12;
constexpr int MARGIN_TOP    = 10;
constexpr int MARGIN_BOTTOM = 34;

/** Tick marks per axis. */
constexpr int DIVISIONS = 4;

/** A "round" step (1, 2 or 5 × 10^n) that splits the span into about `divisions` parts. */
float niceStep(float span, int divisions) {
    if (span <= 0.0f || divisions <= 0) return 0.0f;
    const float raw = span / static_cast<float>(divisions);
    const float magnitude = std::pow(10.0f, std::floor(std::log10(raw)));
    const float normalized = raw / magnitude;
    float step = 10.0f;
    if (normalized <= 1.0f) {
        step = 1.0f;
    } else if (normalized <= 2.0f) {
        step = 2.0f;
    } else if (normalized <= 5.0f) {
        step = 5.0f;
    }
    return step * magnitude;
}

/** Style of the numeric scales: the 8x8 font at double size, so the numbers read from a distance. */
gfx::TextStyle tickStyle() {
    gfx::TextStyle style;
    style.font = &gfx::FONT_8X8;
    style.foreground = COLOR_AXIS;
    style.scale = 2;
    style.opaque = false;
    return style;
}

/** Formats a tick value without trailing zeros ("0", "500", "7.5"). */
void formatTick(char* buffer, size_t size, float value, float step) {
    if (step >= 1.0f) {
        snprintf(buffer, size, "%.0f", static_cast<double>(value));
    } else {
        snprintf(buffer, size, "%.1f", static_cast<double>(value));
    }
}

} // namespace

PlotRange plotRangeFor(AssayType assay) {
    // Each essay has its own force/displacement scale (a peel test peaks at a few hundred newtons,
    // a compression test at two thousand), so the axes follow the assay's profile.
    const AssayProfile& profile = assayProfile(assay);
    const float force = profile.maxForceN * 1.05f;
    const float displacement = profile.maxDispMm * 1.10f;
    if (profile.sign < 0) {
        return PlotRange{ -displacement, 0.0f, -force, 0.0f };
    }
    return PlotRange{ 0.0f, displacement, 0.0f, force };
}

Plot::~Plot() {
    detach();
}

bool Plot::attach(lv_obj_t* parent, int w, int h) {
    detach();
    image_ = lv_image_create(parent);
    lv_obj_set_size(image_, LV_PCT(100), LV_PCT(100));
    lv_obj_remove_flag(image_, LV_OBJ_FLAG_SCROLLABLE);
    // lv_image_set_inner_align() is NOT exported by the firmware (see
    // lvgl-module/source/symbols.c), so it can't be used by apps. The canvas is
    // resized 1:1 to the widget, so the default alignment is fine.
    resize(w, h);
    return canvas_ != nullptr;
}

void Plot::detach() {
    canvas_.reset();
    image_ = nullptr;
    w_ = 0;
    h_ = 0;
}

void Plot::resize(int w, int h) {
    if (w <= 0 || h <= 0) return;
    if (w == w_ && h == h_ && canvas_ && canvas_->valid()) return;
    w_ = w;
    h_ = h;

    // Recreate only the canvas; the accumulated points are kept (they are in force/displacement
    // space, not pixel space), so the curve survives a portrait/landscape switch.
    canvas_ = std::make_unique<gfx::Canvas>(w, h);
    if (!canvas_->valid()) {
        canvas_.reset();
        return;
    }
    updateDescriptor();
    // Pin the widget to the canvas size: any difference between them makes LVGL draw the image
    // through the scaled (per-pixel) path instead of a straight blit, which is far too slow.
    if (image_ != nullptr) {
        lv_obj_set_size(image_, w, h);
    }
}

void Plot::updateDescriptor() {
    if (image_ == nullptr || !canvas_) return;
    struct PixelBuffer* buffer = canvas_->buffer();
    dsc_.header.magic = LV_IMAGE_HEADER_MAGIC;
    dsc_.header.cf = LV_COLOR_FORMAT_RGB565;
    dsc_.header.flags = 0;
    dsc_.header.w = static_cast<uint16_t>(canvas_->width());
    dsc_.header.h = static_cast<uint16_t>(canvas_->height());
    dsc_.header.stride = static_cast<uint16_t>(pixel_buffer_get_stride_bytes(buffer));
    dsc_.data_size = static_cast<uint32_t>(dsc_.header.stride) * dsc_.header.h;
    dsc_.data = static_cast<const uint8_t*>(pixel_buffer_get_data(buffer));
    dsc_.reserved = nullptr;
    dsc_.reserved_2 = nullptr;
    lv_image_set_src(image_, &dsc_);
}

void Plot::beginData(const PlotRange& range) {
    range_ = range;
    points_.clear();
    points_.reserve(MAX_POINTS + 1);
}

void Plot::addSample(const Sample& sample) {
    if (points_.size() >= MAX_POINTS) {
        // Halve the curve: keeps the memory bounded and the samples in chronological order, which is
        // what preserves the shape (including a curve that comes back on itself).
        size_t kept = 0;
        for (size_t i = 0; i < points_.size(); i += 2) {
            points_[kept++] = points_[i];
        }
        points_.resize(kept);
    }
    points_.push_back(sample);
}

int Plot::mapX(float displacementMm, int left, int width) const {
    const float span = range_.dispMax - range_.dispMin;
    if (span <= 0.0f) return left;
    float t = (displacementMm - range_.dispMin) / span;
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    return left + static_cast<int>(t * static_cast<float>(width) + 0.5f);
}

int Plot::mapY(float forceN, int top, int height) const {
    const float span = range_.forceMax - range_.forceMin;
    if (span <= 0.0f) return top + height;
    float t = (forceN - range_.forceMin) / span;
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    return top + height - static_cast<int>(t * static_cast<float>(height) + 0.5f);
}

void Plot::render() {
    if (!canvas_ || image_ == nullptr) return;
    gfx::Surface& surface = canvas_->surface();
    const int w = canvas_->width();
    const int h = canvas_->height();

    surface.clear(COLOR_BACKGROUND);

    const int left = MARGIN_LEFT;
    const int top = MARGIN_TOP;
    const int right = w - MARGIN_RIGHT;
    const int bottom = h - MARGIN_BOTTOM;
    const int plotWidth = right - left;
    const int plotHeight = bottom - top;
    if (plotWidth <= 0 || plotHeight <= 0) {
        lv_obj_invalidate(image_);
        return;
    }


    // Numeric scales: a "round" step per axis, with a grid line and the value next to it.
    char label[16];
    constexpr int CHAR_WIDTH = 16; // gfx::FONT_8X8 at scale 2 advances 16 px per character

    const float dispStep = niceStep(range_.dispMax - range_.dispMin, DIVISIONS);
    if (dispStep > 0.0f) {
        float value = std::ceil(range_.dispMin / dispStep) * dispStep;
        for (; value <= range_.dispMax + dispStep * 0.001f; value += dispStep) {
            const int x = mapX(value, left, plotWidth);
            surface.vline(x, top, plotHeight + 1, COLOR_GRID);
            formatTick(label, sizeof(label), value, dispStep);
            const int textWidth = static_cast<int>(strlen(label)) * CHAR_WIDTH;
            surface.drawText(x - textWidth / 2, bottom + 6, label, tickStyle());
        }
    }

    const float forceStep = niceStep(range_.forceMax - range_.forceMin, DIVISIONS);
    if (forceStep > 0.0f) {
        float value = std::ceil(range_.forceMin / forceStep) * forceStep;
        for (; value <= range_.forceMax + forceStep * 0.001f; value += forceStep) {
            const int y = mapY(value, top, plotHeight);
            surface.hline(left, y, plotWidth + 1, COLOR_GRID);
            formatTick(label, sizeof(label), value, forceStep);
            const int textWidth = static_cast<int>(strlen(label)) * CHAR_WIDTH;
            surface.drawText(left - 6 - textWidth, y - 8, label, tickStyle());
        }
    }

    // The curve, as a chronological polyline: consecutive samples are joined, so a force that drops
    // after the peak (while the displacement keeps growing) draws a line back instead of a span.
    if (points_.size() == 1) {
        surface.pixel(mapX(points_[0].displacementMm, left, plotWidth),
                      mapY(points_[0].forceN, top, plotHeight), COLOR_LINE);
    }
    for (size_t i = 1; i < points_.size(); i++) {
        const Sample& previous = points_[i - 1];
        const Sample& current = points_[i];
        surface.line(mapX(previous.displacementMm, left, plotWidth),
                     mapY(previous.forceN, top, plotHeight),
                     mapX(current.displacementMm, left, plotWidth),
                     mapY(current.forceN, top, plotHeight),
                     COLOR_LINE);
    }

    lv_obj_invalidate(image_);
}

} // namespace celulacarga
