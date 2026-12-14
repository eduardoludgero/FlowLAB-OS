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
/** Gap between the two mode buttons: they are the main choice, so they get more air. */
constexpr lv_coord_t MODE_GAP = 150;
/** Padding inside a button. */
constexpr lv_coord_t TILE_PAD = 6;
/** Room reserved for the label under the artwork (two lines of the default font). */
constexpr lv_coord_t LABEL_HEIGHT = 48;
/** Height the essay artwork is rasterized to; the width follows each drawing's aspect. */
constexpr lv_coord_t ESSAY_ART_HEIGHT = 280;
/** Height shown on the assay-selection screen: 1.5x the original artwork. */
constexpr lv_coord_t ESSAY_SELECTION_ART_HEIGHT = ESSAY_ART_HEIGHT * 3 / 2;
/** Box of the two mode buttons. */
constexpr lv_coord_t MODE_ART_WIDTH = 281;
constexpr lv_coord_t MODE_ART_HEIGHT = 375;

/** Box of the Up / Down / Emergency image buttons on the motor tab. */
constexpr lv_coord_t MOTOR_ART_WIDTH = 96;
constexpr lv_coord_t MOTOR_ART_HEIGHT = 96;

/** Cell size of the essay grid: the artwork fills the cell width. */
struct GridMetrics {
    int columns = 6;
    lv_coord_t cellWidth = 121;
    lv_coord_t cellHeight = 340;
};

/**
 * Grid for a content area of `availableWidth` pixels (already without the screen margins).
 * Always measured against the area the grid really has: the window can be narrower than the
 * display (the OS reserves insets), and a grid sized from the display would run off the edge.
 *
 * The column count targets a cell of about 170 px, which is what keeps the labels readable: with
 * narrower cells LVGL has to break words in the middle ("Arrancame" / "nto").
 */
inline GridMetrics essayGridForWidth(lv_coord_t availableWidth) {
    GridMetrics metrics;
    int columns = availableWidth / 170;
    if (columns < 3) columns = 3;
    if (columns > 8) columns = 8;
    metrics.columns = columns;
    const lv_coord_t usable = availableWidth - columns * TILE_GAP;
    metrics.cellWidth = usable > 0 ? usable / columns : availableWidth;
    metrics.cellHeight = ESSAY_ART_HEIGHT + LABEL_HEIGHT + 2 * TILE_PAD + 4;
    return metrics;
}

/** Grid of the essay screen, from the width of the display (used before the window exists). */
inline GridMetrics essayGrid(lv_coord_t screenWidth) {
    return essayGridForWidth(screenWidth - 2 * SCREEN_MARGIN);
}

/** Width the essay artwork is rasterized to, so it fills a grid cell. */
inline lv_coord_t essayArtWidth(lv_coord_t screenWidth) {
    return essayGrid(screenWidth).cellWidth - 2 * TILE_PAD;
}

/**
 * Box the artwork is actually rasterized to. It leaves a small margin inside the cell: the window
 * can be a few pixels narrower than the display, and a drawing wider than its box would be clipped.
 */
inline lv_coord_t essayRasterWidth(lv_coord_t screenWidth) {
    const lv_coord_t width = essayArtWidth(screenWidth) - 8;
    return width > 0 ? width : essayArtWidth(screenWidth);
}

/** Width the assay-selection artwork is rasterized to (1.5x the full-size copy). */
inline lv_coord_t essaySelectionRasterWidth(lv_coord_t screenWidth) {
    const lv_coord_t width = essayRasterWidth(screenWidth) * 3 / 2;
    return width > 0 ? width : 1;
}

} // namespace layout

} // namespace celulacarga
