#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include <tactility/freertos/task.h>

#include <atomic>

namespace celulacarga {

enum class EmailStatus : uint8_t {
    Idle,
    Sending,
    Sent,
    Failed,
    NoSecret,
    Busy,
};

/**
 * Envia um CSV ao relay do Google Apps Script, em uma task própria.
 *
 * O SHARED_SECRET fica em Preferences (email.properties), nunca no código-fonte.
 * A URL do Web App é fixa em EmailConfig.h.
 */
class EmailSender {
public:
    EmailSender() = default;
    ~EmailSender();

    /** Starts a background send. Returns false when another send is already running. */
    bool send(const std::string& csvPath, const std::string& to, const std::string& subject);

    /** Waits for the current send (up to a few seconds) and releases the task handle. */
    void stop();

    EmailStatus status() const { return state_.load(); }

    static bool saveSecret(const char* secret);
    static bool loadSecret(char* out, size_t outSize);
    static bool hasSecret();

private:
    static void taskMain(void* argument);
    void run();
    bool performRequest(const std::string& json, EmailStatus& result);

    std::string path_;
    std::string to_;
    std::string subject_;
    TaskHandle_t task_ = nullptr;
    std::atomic<EmailStatus> state_ { EmailStatus::Idle };
    std::atomic<bool> stopRequested_ { false };
    std::atomic<bool> taskDone_ { true };
};

} // namespace celulacarga
