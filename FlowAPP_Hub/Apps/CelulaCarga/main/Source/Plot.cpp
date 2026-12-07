#include "Plot.h"

#include "Assays.h"

#include <graphics/pixel_buffer.h>

#include <algorithm>
#include <cfloat>

namespace celulacarga {

namespace {

constexpr uint16_t COLOR_BACKGROUND = 0x0000; // black
constexpr uint16_t COLOR_GRID       = 0x3186; // grey
constexpr uint16_t COLOR_AXIS       = 0xE71C; // light grey
constexpr uint16_t COLOR_LINE       = 0x07E0; // green

} // namespace

PlotRange plotRangeFor(AssayType assay) {
    // Each essay has its own force/displacement scale (a peel test peaks at a few hundred newtons,
    // a compression test at two thousand), so the axes follow the assay's profile.
    const AssayProfile& profile = assayProfile(assay);
    const float force = profile.maxForceN * 1.05f;
    const float displacement = profile.maxDispMm * 1.10f;
    if (profile.sign < 0) {
        return PlotRange{ -force, 0.0f, -displacement, 0.0f };
    }
    return PlotRange{ 0.0f, force, 0.0f, displacement };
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

    // Recreate only the canvas; the accumulated bins are kept (they are in force space,
    // not pixel space), so the curve survives a portrait/landscape switch.
    canvas_ = std::make_unique<gfx::Canvas>(w, h);
    if (!canvas_->valid()) {
        canvas_.reset();
        return;
    }
    updateDescriptor();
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
    binMin_.assign(NUM_BINS, FLT_MAX);
    binMax_.assign(NUM_BINS, -FLT_MAX);
}

int Plot::binFor(float forceN) const {
    const float span = range_.xMax - range_.xMin;
    if (span <= 0.0f) return 0;
    int bin = static_cast<int>((forceN - range_.xMin) / span * (NUM_BINS - 1) + 0.5f);
    if (bin < 0) bin = 0;
    if (bin >= NUM_BINS) bin = NUM_BINS - 1;
    return bin;
}

void Plot::addSample(const Sample& sample) {
    if (binMin_.empty()) return;
    const int bin = binFor(sample.forceN);
    const float y = sample.displacementMm;
    if (y < binMin_[static_cast<size_t>(bin)]) binMin_[static_cast<size_t>(bin)] = y;
    if (y > binMax_[static_cast<size_t>(bin)]) binMax_[static_cast<size_t>(bin)] = y;
}

void Plot::render() {
    if (!canvas_ || image_ == nullptr) return;
    gfx::Surface& surface = canvas_->surface();
    const int w = canvas_->width();
    const int h = canvas_->height();

    surface.clear(COLOR_BACKGROUND);

    const int left = MARGIN;
    const int top = MARGIN;
    const int right = w - MARGIN - 1;
    const int bottom = h - MARGIN - 1;
    const int plotWidth = right - left;
    const int plotHeight = bottom - top;
    if (plotWidth <= 0 || plotHeight <= 0) {
        lv_obj_invalidate(image_);
        return;
    }

    // Grid + border.
    constexpr int GRID_X = 4;
    constexpr int GRID_Y = 4;
    for (int i = 0; i <= GRID_X; i++) {
        const int x = left + plotWidth * i / GRID_X;
        surface.vline(x, top, plotHeight + 1, COLOR_GRID);
    }
    for (int i = 0; i <= GRID_Y; i++) {
        const int y = top + plotHeight * i / GRID_Y;
        surface.hline(left, y, plotWidth + 1, COLOR_GRID);
    }
    surface.drawRect(left, top, plotWidth + 1, plotHeight + 1, COLOR_AXIS);

    auto mapY = [&](float value) {
        const float span = range_.yMax - range_.yMin;
        if (span <= 0.0f) return bottom;
        float t = (value - range_.yMin) / span;
        if (t < 0.0f) t = 0.0f;
        if (t > 1.0f) t = 1.0f;
        return static_cast<int>(bottom - t * plotHeight);
    };

    // Draw the accumulated data: map each pixel column back to its force range, merge the
    // min/max of the bins that fall into it, and draw a vertical span.
    const float forceSpan = range_.xMax - range_.xMin;
    if (forceSpan > 0.0f && !binMin_.empty()) {
        for (int column = left; column <= right; column++) {
            const float f0 = range_.xMin + forceSpan * (column - left) / static_cast<float>(plotWidth);
            const float f1 = range_.xMin + forceSpan * (column - left + 1) / static_cast<float>(plotWidth);
            int b0 = binFor(f0);
            int b1 = binFor(f1);
            if (b1 < b0) std::swap(b0, b1);

            float yMin = FLT_MAX;
            float yMax = -FLT_MAX;
            for (int b = b0; b <= b1; b++) {
                if (binMax_[static_cast<size_t>(b)] >= binMin_[static_cast<size_t>(b)]) {
                    yMin = std::min(yMin, binMin_[static_cast<size_t>(b)]);
                    yMax = std::max(yMax, binMax_[static_cast<size_t>(b)]);
                }
            }
            if (yMax < yMin) continue;

            int y0 = mapY(yMin);
            int y1 = mapY(yMax);
            if (y1 < y0) std::swap(y0, y1);
            surface.vline(column, y0, y1 - y0 + 1, COLOR_LINE);
        }
    }

    // Axis unit labels (ASCII, as the gfx bitmap fonts cover ASCII/Latin-1).
    surface.drawText(right - 8, bottom - 8, "N", gfx::FONT_5X7, COLOR_AXIS);
    surface.drawText(left + 2, top + 1, "mm", gfx::FONT_5X7, COLOR_AXIS);

    lv_obj_invalidate(image_);
}

} // namespace celulacarga
