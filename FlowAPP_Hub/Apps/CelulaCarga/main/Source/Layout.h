#pragma once

#include <lvgl/lvgl.h>

namespace celulacarga {

/**
 * Metrics of the image-button grids, shared by the UI (which lays the buttons out) and main()
 * (which rasterizes the artwork to the size the grid will show it at).
 */
namespace layout {

/** Margin around the button grid. */
constexpr lv_coord_t SCREEN_MARGIN = 12;
/** Gap between two buttons, horizontally and vertically. */
constexpr lv_coord_t TILE_GAP = 10;
/** Padding inside a button. */
constexpr lv_coord_t TILE_PAD = 6;
/** Room reserved for the label under the artwork (two lines of the small font). */
constexpr lv_coord_t LABEL_HEIGHT = 44;
/** Height the essay artwork is rasterized to; the width follows each drawing's aspect. */
constexpr lv_coord_t ESSAY_ART_HEIGHT = 300;
/** Bigger box for the two mode buttons. */
constexpr lv_coord_t MODE_ART_WIDTH = 320;
constexpr lv_coord_t MODE_ART_HEIGHT = 420;

/** Cell size of the essay grid on a screen of the given width: the artwork fills the cell width. */
struct GridMetrics {
    int columns = 6;
    lv_coord_t cellWidth = 121;
    lv_coord_t cellHeight = 360;
};

inline GridMetrics essayGrid(lv_coord_t screenWidth) {
    GridMetrics metrics;
    if (screenWidth >= 900) {
        metrics.columns = 7;
    } else if (screenWidth >= 700) {
        metrics.columns = 6;
    } else if (screenWidth >= 500) {
        metrics.columns = 4;
    } else {
        metrics.columns = 3;
    }
    const lv_coord_t usable = screenWidth - 2 * SCREEN_MARGIN - (metrics.columns - 1) * TILE_GAP;
    metrics.cellWidth = usable / metrics.columns;
    metrics.cellHeight = ESSAY_ART_HEIGHT + LABEL_HEIGHT + 2 * TILE_PAD + 4;
    return metrics;
}

/** Width the essay artwork is rasterized to, so it fills a grid cell. */
inline lv_coord_t essayArtWidth(lv_coord_t screenWidth) {
    return essayGrid(screenWidth).cellWidth - 2 * TILE_PAD;
}

} // namespace layout

} // namespace celulacarga
