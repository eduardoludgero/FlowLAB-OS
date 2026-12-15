#pragma once

#include <lvgl/lvgl.h>

#include <cstddef>
#include <string>
#include <vector>

namespace celulacarga {

/**
 * One image button: the artwork of an .svg file of the app's asset folder, plus the label that the
 * file name carries ("Ensaio-de-Tracao.svg" -> "Tração").
 *
 * The artwork is either rasterized here (SVG without an embedded raster image) or kept as the
 * compressed PNG bytes of a file with the same name, which LVGL decodes on the first draw. Both
 * buffers are owned by the button and released with freeImageButtons().
 */
struct ImageButton {
    std::string fileName;
    std::string label;
    lv_image_dsc_t image {};
    /** Decoded ARGB8888 pixels, when the artwork came from an SVG. */
    void* pixels = nullptr;
    /** Compressed PNG bytes, when the artwork came from a PNG next to the SVG. */
    void* encoded = nullptr;
    size_t encodedSize = 0;
};

/**
 * Optional filter for loadImageButtons(): only files whose name is accepted become buttons. The
 * rest stay in the folder (their artwork isn't even read), so a test can be hidden without losing
 * its image.
 */
using AssetFileFilter = bool (*)(const std::string& fileName);

/**
 * Lists the .svg files of an app asset folder, rasterizes each one so it fits maxWidth x maxHeight
 * and derives its label from the file name. Files are sorted by name, so the grid order is stable.
 *
 * Reads files and rasterizes them, so it must not be called on the LVGL task: call it from main()
 * before the window is created.
 *
 * A file that can't be parsed is kept as a label-only button (image.data == nullptr).
 */
std::vector<ImageButton> loadImageButtons(const char* assetFolder, int maxWidth, int maxHeight,
                                          AssetFileFilter accept = nullptr, bool allowUpscale = false);

/** Releases the pixels of every button and empties the list. */
void freeImageButtons(std::vector<ImageButton>& buttons);

/** The label carried by an asset file name: "Ensaio-de-Tracao-e-Torcao.svg" -> "Tração e Torção". */
std::string labelFromFileName(const std::string& fileName);

} // namespace celulacarga
