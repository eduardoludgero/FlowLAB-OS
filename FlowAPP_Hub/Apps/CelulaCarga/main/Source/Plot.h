#pragma once

#include "Types.h"

#include <gfx/Gfx.h>

#include <memory>
#include <vector>

#include <lvgl/lvgl.h>

namespace celulacarga {

/** Axis bounds for the plot. */
struct PlotRange {
    float xMin = 0.0f; // Força (N)
    float xMax = 1.0f;
    float yMin = 0.0f; // Deformação (mm)
    float yMax = 1.0f;
};

/** @return the plot range of a given assay (its own force/displacement scale). */
PlotRange plotRangeFor(AssayType assay);

/**
 * Lightweight line plot drawn with the `gfx` library (outside LVGL) into an off-screen
 * RGB565 canvas, then presented through an LVGL image widget.
 *
 * The curve is kept as a bounded, chronological polyline: when the buffer is full, every second
 * point is dropped. Keeping the samples in time order is what makes a curve that comes back
 * (force dropping after the peak while the displacement still grows) draw as a line instead of
 * filling the area between its two branches.
 */
class Plot {
public:
    /** Samples kept before the curve is decimated by half. */
    static constexpr size_t MAX_POINTS = 1024;

    ~Plot();

    /** Creates the image widget under `parent` and a canvas of `w`x`h`. */
    bool attach(lv_obj_t* parent, int w, int h);
    /** Recreates the canvas when the widget size changes (keeps the accumulated data). */
    void resize(int w, int h);
    /** Detaches the image widget and frees the canvas. */
    void detach();

    /** Resets the accumulated data for a new run with the given range. */
    void beginData(const PlotRange& range);
    /** Appends one sample to the curve. */
    void addSample(const Sample& sample);
    /** Redraws the plot and invalidates the image widget. */
    void render();

    lv_obj_t* image() const { return image_; }

private:
    void updateDescriptor();
    int mapX(float forceN, int left, int width) const;
    int mapY(float displacementMm, int bottom, int height) const;

    static constexpr int MARGIN = 8;

    lv_obj_t* image_ = nullptr;
    std::unique_ptr<gfx::Canvas> canvas_;
    lv_image_dsc_t dsc_{};
    int w_ = 0;
    int h_ = 0;

    PlotRange range_;
    std::vector<Sample> points_;
};

} // namespace celulacarga
