#include "CsvWriter.h"

#include "Types.h"

#include <tactility/file_ops.h>
#include <tactility/log.h>

#include <cstdio>
#include <cstring>
#include <ctime>
#include <sys/stat.h>

namespace celulacarga {

namespace {

constexpr auto* TAG = "CelulaCarga";

// Owned by the queued job so it stays valid until the file_ops task runs it.
struct WriteJob {
    std::string directory;
    std::string path;
    std::string data;
    bool create;
};

void writeJob(void* argument) {
    auto* job = static_cast<WriteJob*>(argument);
    if (job->create) {
        mkdir(job->directory.c_str(), 0755);
    }
    FILE* file = fopen(job->path.c_str(), job->create ? "w" : "a");
    if (file != nullptr) {
        if (!job->data.empty()) {
            fwrite(job->data.data(), 1, job->data.size(), file);
        }
        fclose(file);
    } else {
        LOG_W(TAG, "Could not open CSV file");
    }
    delete job;
}

/** Removes '@' and other characters that are unsafe in a filename. */
std::string sanitizeSubject(const std::string& subject) {
    std::string out;
    out.reserve(subject.size());
    for (const char c : subject) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.') {
            out += c;
        } else if (c == ' ') {
            out += '_';
        }
        // '@' and everything else are dropped
    }
    if (out.empty()) {
        out = "ensaio";
    }
    return out;
}

} // namespace

void CsvWriter::start(const std::string& directory, const std::string& subject,
                      const std::string& header) {
    stop();

    if (directory.empty()) {
        // No user-data directory: the app still runs, just without recording.
        LOG_W(TAG, "No data directory; CSV recording disabled");
        return;
    }

    directory_ = directory;

    const time_t now = time(nullptr);
    struct tm tm {};
    localtime_r(&now, &tm);
    char stamp[32];
    strftime(stamp, sizeof(stamp), "%Y%m%d_%H%M%S", &tm);

    fileName_ = sanitizeSubject(subject) + "_" + stamp + ".csv";
    path_ = directory_ + "/" + fileName_;
    recording_ = true;

    // Create/truncate the file and write the header (deferred to the file_ops task).
    const std::string headerLine = header.empty()
        ? std::string("tempo [s];forca [N];deslocamento [mm]\n")
        : header;
    queueWrite(headerLine, true);
}

void CsvWriter::write(float timeSec, float forceN, float displacementMm) {
    if (!recording_) return;
    char line[64];
    const int length = snprintf(line, sizeof(line), "%.3f;%.2f;%.4f\n", timeSec, forceN, displacementMm);
    if (length > 0) {
        buffer_.append(line, static_cast<size_t>(length));
    }
    if (buffer_.size() >= FLUSH_SIZE) {
        flush();
    }
}

void CsvWriter::writeLine(const std::string& line) {
    if (!recording_) return;
    buffer_.append(line);
    if (buffer_.size() >= FLUSH_SIZE) {
        flush();
    }
}

void CsvWriter::flush() {
    if (buffer_.empty()) return;
    queueWrite(buffer_, false);
    buffer_.clear();
}

void CsvWriter::stop() {
    if (!recording_) return;
    flush();
    recording_ = false;
    fileName_.clear();
    path_.clear();
    directory_.clear();
}

void CsvWriter::queueWrite(const std::string& data, bool create) {
    auto* job = new WriteJob;
    job->directory = directory_;
    job->path = path_;
    job->data = data;
    job->create = create;
    if (file_ops_queue(writeJob, job, nullptr) != ERROR_NONE) {
        LOG_E(TAG, "Failed to queue CSV write");
        delete job;
    }
}

} // namespace celulacarga
