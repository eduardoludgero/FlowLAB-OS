#include "Assets.h"

#include "Types.h"

#include <app/paths.h>
#include <lvgl/svg.h>
#include <tactility/log.h>
#include <tactility/memory.h>

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <sys/stat.h>

namespace celulacarga {

namespace {

constexpr auto* TAG = "CelulaCargaAssets";

/** Pixels with a lower alpha belong to the transparent margin that is trimmed around the artwork. */
constexpr uint8_t ALPHA_THRESHOLD = 8;

/**
 * SVG files above this size are not rasterized: the vector version of a traced photo has tens of
 * thousands of points, takes seconds on the CPU and trips the task watchdog (the idle task never
 * runs). Such artwork belongs in a PNG next to the SVG, which the firmware decodes in a fraction
 * of the time.
 */
constexpr size_t MAX_SVG_BYTES = 200 * 1024;

const MemoryPolicy ASSET_POLICY { 0, MEMORY_CAPABILITY_EXTERNAL, 64 };

/**
 * Words that the asset file names spell without accents. The key is matched case-insensitively
 * against each word of the file name, so a new file gets a correct Portuguese label just by being
 * named "Ensaio-de-<Palavra>.svg". Unknown words are shown as they are.
 */
constexpr struct {
    const char* plain;
    const char* accented;
} WORDS[] = {
    { "Tracao", "Tração" },
    { "Compressao", "Compressão" },
    { "Flexao", "Flexão" },
    { "Torcao", "Torção" },
    { "Indentacao", "Indentação" },
    { "Perfuracao", "Perfuração" },
    { "Aderencia", "Aderência" },
    { "Medicao", "Medição" },
};

bool equalsIgnoreCase(const std::string& a, const char* b) {
    size_t i = 0;
    for (; i < a.size() && b[i] != '\0'; i++) {
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return i == a.size() && b[i] == '\0';
}

bool startsWithIgnoreCase(const std::string& text, const char* prefix) {
    const size_t length = strlen(prefix);
    if (text.size() < length) return false;
    for (size_t i = 0; i < length; i++) {
        if (std::tolower(static_cast<unsigned char>(text[i])) != std::tolower(static_cast<unsigned char>(prefix[i]))) {
            return false;
        }
    }
    return true;
}

bool endsWithIgnoreCase(const std::string& text, const char* suffix) {
    const size_t length = strlen(suffix);
    if (text.size() < length) return false;
    return startsWithIgnoreCase(text.substr(text.size() - length), suffix);
}

std::string stemOf(const std::string& fileName) {
    const size_t dot = fileName.find_last_of('.');
    return dot == std::string::npos ? fileName : fileName.substr(0, dot);
}

/** Reads the width/height of the SVG's root element. */
bool readSvgSize(const std::string& path, float& width, float& height) {
    FILE* file = fopen(path.c_str(), "rb");
    if (file == nullptr) return false;
    char head[2048];
    const size_t length = fread(head, 1, sizeof(head) - 1, file);
    fclose(file);
    head[length] = '\0';

    const char* root = strstr(head, "<svg");
    if (root == nullptr) return false;
    const char* end = strchr(root, '>');
    if (end == nullptr) return false;

    const char* widthAttr = strstr(root, "width=\"");
    const char* heightAttr = strstr(root, "height=\"");
    if (widthAttr == nullptr || heightAttr == nullptr || widthAttr > end || heightAttr > end) return false;

    const float w = strtof(widthAttr + strlen("width=\""), nullptr);
    const float h = strtof(heightAttr + strlen("height=\""), nullptr);
    if (w <= 0.0f || h <= 0.0f) return false;

    width = w;
    height = h;
    return true;
}

/** Reads a whole file into a PSRAM-backed buffer. */
bool readFile(const std::string& path, uint8_t** outData, size_t* outSize) {
    FILE* file = fopen(path.c_str(), "rb");
    if (file == nullptr) return false;
    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return false;
    }
    const long length = ftell(file);
    if (length <= 0 || fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return false;
    }
    auto* data = static_cast<uint8_t*>(memory_alloc_with_policy(static_cast<size_t>(length), &ASSET_POLICY));
    if (data == nullptr) {
        fclose(file);
        return false;
    }
    const size_t read = fread(data, 1, static_cast<size_t>(length), file);
    fclose(file);
    if (read != static_cast<size_t>(length)) {
        memory_free(data);
        return false;
    }
    *outData = data;
    *outSize = static_cast<size_t>(length);
    return true;
}

/** Copies the artwork's non-transparent pixels out of the rasterizer's square buffer. */
void cropToArtwork(ImageButton& button, const lv_draw_buf_t* buffer) {
    const uint32_t width = buffer->header.w;
    const uint32_t height = buffer->header.h;
    const uint32_t stride = buffer->header.stride != 0 ? buffer->header.stride : width * 4;
    const uint8_t* source = buffer->data;

    uint32_t minX = width;
    uint32_t maxX = 0;
    uint32_t minY = height;
    uint32_t maxY = 0;
    for (uint32_t y = 0; y < height; y++) {
        const uint8_t* row = source + y * stride;
        bool rowUsed = false;
        for (uint32_t x = 0; x < width; x++) {
            if (row[x * 4 + 3] > ALPHA_THRESHOLD) {
                if (x < minX) minX = x;
                if (x > maxX) maxX = x;
                rowUsed = true;
            }
        }
        if (rowUsed) {
            if (y < minY) minY = y;
            maxY = y;
        }
    }
    if (maxX < minX || maxY < minY) return; // nothing drawn

    const uint32_t artWidth = maxX - minX + 1;
    const uint32_t artHeight = maxY - minY + 1;
    const size_t bytes = static_cast<size_t>(artWidth) * artHeight * 4;

    auto* pixels = static_cast<uint8_t*>(memory_alloc_with_policy(bytes, &ASSET_POLICY));
    if (pixels == nullptr) {
        LOG_W(TAG, "No memory for %s", button.fileName.c_str());
        return;
    }

    for (uint32_t y = 0; y < artHeight; y++) {
        memcpy(pixels + y * artWidth * 4,
               source + (minY + y) * stride + minX * 4,
               artWidth * 4);
    }

    button.pixels = pixels;
    button.image.header.magic = LV_IMAGE_HEADER_MAGIC;
    button.image.header.cf = LV_COLOR_FORMAT_ARGB8888;
    button.image.header.flags = 0;
    button.image.header.w = static_cast<uint16_t>(artWidth);
    button.image.header.h = static_cast<uint16_t>(artHeight);
    button.image.header.stride = static_cast<uint16_t>(artWidth * 4);
    button.image.data_size = static_cast<uint32_t>(bytes);
    button.image.data = pixels;
    button.image.reserved = nullptr;
    button.image.reserved_2 = nullptr;
}

/**
 * A PNG next to the .svg (same name) is handed to LVGL as-is: the firmware registers a PNG image
 * decoder, so the bytes stay in memory and are decoded (and cached) on the first draw. That's how
 * artwork that nanosvg can't draw - an SVG with an embedded JPEG, for example - still shows up.
 */
bool loadPng(ImageButton& button, const std::string& path) {
    uint8_t* data = nullptr;
    size_t size = 0;
    if (!readFile(path, &data, &size)) return false;

    // Width/height live in the IHDR chunk (bytes 16..23, big endian). Knowing them up front lets
    // the layout size the tile to the artwork instead of trusting the decoding step.
    uint32_t width = 0;
    uint32_t height = 0;
    if (size >= 24 && data[0] == 0x89 && data[1] == 'P' && data[2] == 'N' && data[3] == 'G') {
        width = (static_cast<uint32_t>(data[16]) << 24) | (static_cast<uint32_t>(data[17]) << 16) |
                (static_cast<uint32_t>(data[18]) << 8) | data[19];
        height = (static_cast<uint32_t>(data[20]) << 24) | (static_cast<uint32_t>(data[21]) << 16) |
                 (static_cast<uint32_t>(data[22]) << 8) | data[23];
    }

    button.encoded = data;
    button.encodedSize = size;
    button.image.header.magic = LV_IMAGE_HEADER_MAGIC;
    // The PNG decoder reads the real values from the bytes; these are for the layout and the log.
    button.image.header.cf = LV_COLOR_FORMAT_ARGB8888;
    button.image.header.flags = 0;
    button.image.header.w = static_cast<uint16_t>(width);
    button.image.header.h = static_cast<uint16_t>(height);
    button.image.header.stride = 0;
    button.image.data_size = static_cast<uint32_t>(size);
    button.image.data = data;
    button.image.reserved = nullptr;
    button.image.reserved_2 = nullptr;
    LOG_I(TAG, "%s: PNG %ux%u (%u bytes)", button.fileName.c_str(),
          static_cast<unsigned>(width), static_cast<unsigned>(height), static_cast<unsigned>(size));
    return true;
}

} // namespace

std::string labelFromFileName(const std::string& fileName) {
    std::string label = fileName;
    const size_t dot = label.find_last_of('.');
    if (dot != std::string::npos) label.resize(dot);

    for (char& c : label) {
        if (c == '-' || c == '_') c = ' ';
    }

    // The folder already names the kind of button, so the label only carries the subject.
    if (startsWithIgnoreCase(label, "Ensaio de ")) {
        label.erase(0, strlen("Ensaio de "));
    } else if (startsWithIgnoreCase(label, "Ensaio ")) {
        label.erase(0, strlen("Ensaio "));
    } else if (startsWithIgnoreCase(label, "Modo ")) {
        label.erase(0, strlen("Modo "));
    }

    // Accent the words that the file names spell in ASCII.
    size_t start = 0;
    while (start <= label.size()) {
        size_t end = label.find(' ', start);
        if (end == std::string::npos) end = label.size();
        const std::string word = label.substr(start, end - start);
        for (const auto& entry : WORDS) {
            if (equalsIgnoreCase(word, entry.plain)) {
                label.replace(start, word.size(), entry.accented);
                break;
            }
        }
        start = end + 1;
    }

    return label;
}

std::vector<ImageButton> loadImageButtons(const char* assetFolder, int maxWidth, int maxHeight) {
    std::vector<ImageButton> buttons;

    char directory[256];
    if (app_paths_get_assets_path(APP_ID, assetFolder, directory, sizeof(directory)) != ERROR_NONE) {
        LOG_W(TAG, "No assets folder %s", assetFolder);
        return buttons;
    }

    // One button per drawing: .svg and .png with the same name are the same button (the PNG wins).
    struct FilePair {
        std::string stem;
        std::string svg;
        std::string png;
    };
    std::vector<FilePair> files;

    DIR* folder = opendir(directory);
    if (folder == nullptr) {
        LOG_W(TAG, "Can't open %s", directory);
        return buttons;
    }
    while (dirent* entry = readdir(folder)) {
        const std::string name = entry->d_name;
        if (name == "." || name == "..") continue;
        const bool isSvg = endsWithIgnoreCase(name, ".svg");
        const bool isPng = endsWithIgnoreCase(name, ".png");
        if (!isSvg && !isPng) continue;

        const std::string stem = stemOf(name);
        auto it = std::find_if(files.begin(), files.end(), [&](const FilePair& pair) { return pair.stem == stem; });
        if (it == files.end()) {
            files.push_back(FilePair{ stem, "", "" });
            it = files.end() - 1;
        }
        if (isSvg) {
            it->svg = name;
        } else {
            it->png = name;
        }
    }
    closedir(folder);
    std::sort(files.begin(), files.end(),
              [](const FilePair& a, const FilePair& b) { return a.stem < b.stem; });

    if (maxWidth <= 0 || maxHeight <= 0) {
        maxWidth = 120;
        maxHeight = 300;
    }

    for (const FilePair& file : files) {
        ImageButton button;
        button.fileName = file.svg.empty() ? file.png : file.svg;
        button.label = labelFromFileName(button.fileName);

        if (!file.png.empty() && loadPng(button, std::string(directory) + "/" + file.png)) {
            buttons.push_back(button);
            continue;
        }
        if (file.svg.empty()) {
            LOG_W(TAG, "Can't read %s", button.fileName.c_str());
            buttons.push_back(button);
            continue;
        }

        const std::string path = std::string(directory) + "/" + file.svg;

        struct stat info {};
        const size_t svgBytes = stat(path.c_str(), &info) == 0 ? static_cast<size_t>(info.st_size) : 0;
        if (svgBytes > MAX_SVG_BYTES) {
            LOG_W(TAG, "%s: %u bytes is too heavy to rasterize (limit %u bytes); add a PNG with the "
                       "same name next to it",
                  file.svg.c_str(), static_cast<unsigned>(svgBytes), static_cast<unsigned>(MAX_SVG_BYTES));
            buttons.push_back(button);
            vTaskDelay(pdMS_TO_TICKS(1));
            continue;
        }

        // The rasterizer fits the drawing into a square of `size` pixels. Pick the size that makes
        // the drawing as large as possible inside the maxWidth x maxHeight box, never upscaling it:
        // a drawing that is smaller than the box keeps its own pixels (sharper and cheaper).
        float svgWidth = 0.0f;
        float svgHeight = 0.0f;
        float aspect = 1.0f;
        if (readSvgSize(path, svgWidth, svgHeight)) {
            aspect = svgWidth / svgHeight;
        } else {
            LOG_W(TAG, "%s: no width/height in the SVG, assuming a square", file.svg.c_str());
        }
        const float byWidth = aspect < 1.0f ? maxWidth / aspect : static_cast<float>(maxWidth);
        const float byHeight = aspect < 1.0f ? static_cast<float>(maxHeight) : maxHeight * aspect;
        float size = std::min(byWidth, byHeight);
        const float intrinsic = std::max(svgWidth, svgHeight);
        if (intrinsic > 0.0f && size > intrinsic) size = intrinsic;

        lv_draw_buf_t* buffer = nullptr;
        if (size >= 4.0f) {
            buffer = lvgl_svg_rasterize_file(path.c_str(), static_cast<uint32_t>(size));
        }
        if (buffer != nullptr) {
            cropToArtwork(button, buffer);
            lv_draw_buf_destroy(buffer);
        }
        if (button.pixels != nullptr) {
            LOG_I(TAG, "%s: SVG %dx%d (%u bytes) -> %ux%u", file.svg.c_str(),
                  static_cast<int>(svgWidth), static_cast<int>(svgHeight), static_cast<unsigned>(svgBytes),
                  button.image.header.w, button.image.header.h);
        } else {
            LOG_W(TAG, "Could not rasterize %s", file.svg.c_str());
        }

        buttons.push_back(button);

        // Let the idle task (and the rest of the system) breathe between two rasterizations.
        vTaskDelay(pdMS_TO_TICKS(1));
    }

    LOG_I(TAG, "Loaded %u image buttons from %s", static_cast<unsigned>(buttons.size()), assetFolder);
    return buttons;
}

void freeImageButtons(std::vector<ImageButton>& buttons) {
    for (ImageButton& button : buttons) {
        if (button.pixels != nullptr) {
            memory_free(button.pixels);
            button.pixels = nullptr;
        }
        if (button.encoded != nullptr) {
            memory_free(button.encoded);
            button.encoded = nullptr;
        }
        button.image.data = nullptr;
        button.image.data_size = 0;
    }
    buttons.clear();
}

} // namespace celulacarga
