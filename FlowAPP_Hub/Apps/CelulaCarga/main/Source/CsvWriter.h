#pragma once

#include <cstddef>
#include <string>

namespace celulacarga {

/**
 * Buffers CSV rows in RAM and writes them to disk on the kernel's file_ops task.
 *
 * The LVGL task (whose stack lives in PSRAM) must not touch flash, so every fopen/fwrite
 * is deferred through file_ops_queue() — the same mechanism AirMouse uses to save settings.
 */
class CsvWriter {
public:
    /** Creates/truncates the file named after `subject` + current date, and writes the header. */
    void start(const std::string& directory, const std::string& subject);

    /** Appends one row "tempo [s];forca [N];deslocamento [mm]". */
    void write(float timeSec, float forceN, float displacementMm);

    /** Flushes the RAM buffer to disk. */
    void flush();

    /** Flushes and closes the logical recording (the file itself is opened per job). */
    void stop();

    bool isRecording() const { return recording_; }
    const std::string& fileName() const { return fileName_; }

private:
    void queueWrite(const std::string& data, bool create);

    static constexpr size_t FLUSH_SIZE = 4096;

    std::string directory_;
    std::string path_;
    std::string fileName_;
    std::string buffer_;
    bool recording_ = false;
};

} // namespace celulacarga
