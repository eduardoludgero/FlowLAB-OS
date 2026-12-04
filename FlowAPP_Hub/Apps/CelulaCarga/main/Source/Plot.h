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

/** @return the fixed plot range for a given assay. */
PlotRange plotRangeFor(AssayType assay);

/**
 * Lightweight line plot drawn with the `gfx` library (outside LVGL) into an off-screen
 * RGB565 canvas, then presented through an LVGL image widget.
 *
 * The same instance is reused by the student and the teacher mode. Data is accumulated as
 * per-bin min/max of the displacement over a FIXED number of force bins (independent of the
 * canvas size), so the plot never stores every raw sample and survives a resize (e.g. a
 * portrait/landscape switch) without losing the curve.
 */
class Plot {
public:
    /** Fixed number of force bins the data is accumulated into. */
    static constexpr int NUM_BINS = 512;

    ~Plot();

    /** Creates the image widget under `parent` and a canvas of `w`x`h`. */
    bool attach(lv_obj_t* parent, int w, int h);
    /** Recreates the canvas when the widget size changes (keeps the accumulated data). */
    void resize(int w, int h);
    /** Detaches the image widget and frees the canvas. */
    void detach();

    /** Resets the accumulated data for a new run with the given range. */
    void beginData(const PlotRange& range);
    /** Feeds one sample into the per-bin min/max. */
    void addSample(const Sample& sample);
    /** Redraws the plot and invalidates the image widget. */
    void render();

    lv_obj_t* image() const { return image_; }

private:
    void updateDescriptor();
    int binFor(float forceN) const;

    static constexpr int MARGIN = 8;

    lv_obj_t* image_ = nullptr;
    std::unique_ptr<gfx::Canvas> canvas_;
    lv_image_dsc_t dsc_{};
    int w_ = 0;
    int h_ = 0;

    PlotRange range_;
    std::vector<float> binMin_;
    std::vector<float> binMax_;
};

} // namespace celulacarga
