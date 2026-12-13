#include "EmailSender.h"

#include "EmailConfig.h"
#include "Types.h"

#include <app/paths.h>

#include <cJSON.h>
#include <esp_crt_bundle.h>
#include <esp_http_client.h>
#include <tactility/file_ops.h>
#include <tactility/log.h>
#include <tactility/preferences.h>

#include <cstdio>
#include <cstring>

namespace celulacarga {

namespace {

constexpr auto* TAG = "CelulaCarga";
constexpr size_t MAX_CSV_BYTES = 2 * 1024 * 1024;
constexpr size_t PATH_BUFFER_SIZE = 192;
constexpr uint32_t HTTP_TIMEOUT_MS = 25000;
constexpr uint32_t EMAIL_TASK_STACK = 10240;
constexpr UBaseType_t EMAIL_TASK_PRIORITY = 3;

const char BASE64_TABLE[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::string base64Encode(const std::string& input) {
    std::string out;
    out.reserve(((input.size() + 2) / 3) * 4);
    size_t i = 0;
    while (i + 2 < input.size()) {
        const uint32_t value = (static_cast<uint8_t>(input[i]) << 16) |
                               (static_cast<uint8_t>(input[i + 1]) << 8) |
                               static_cast<uint8_t>(input[i + 2]);
        out.push_back(BASE64_TABLE[(value >> 18) & 0x3F]);
        out.push_back(BASE64_TABLE[(value >> 12) & 0x3F]);
        out.push_back(BASE64_TABLE[(value >> 6) & 0x3F]);
        out.push_back(BASE64_TABLE[value & 0x3F]);
        i += 3;
    }
    if (i < input.size()) {
        uint32_t value = static_cast<uint8_t>(input[i]) << 16;
        out.push_back(BASE64_TABLE[(value >> 18) & 0x3F]);
        if (i + 1 < input.size()) {
            value |= static_cast<uint8_t>(input[i + 1]) << 8;
            out.push_back(BASE64_TABLE[(value >> 12) & 0x3F]);
            out.push_back(BASE64_TABLE[(value >> 6) & 0x3F]);
            out.push_back('=');
        } else {
            out.push_back(BASE64_TABLE[(value >> 12) & 0x3F]);
            out.push_back('=');
            out.push_back('=');
        }
    }
    return out;
}

std::string fileNameOf(const std::string& path) {
    const size_t slash = path.find_last_of('/');
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

bool readFile(const std::string& path, std::string& out) {
    FILE* file = fopen(path.c_str(), "rb");
    if (file == nullptr) {
        LOG_W(TAG, "email: could not open CSV");
        return false;
    }
    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return false;
    }
    const long size = ftell(file);
    if (size <= 0 || static_cast<size_t>(size) > MAX_CSV_BYTES) {
        LOG_W(TAG, "email: CSV size invalid (%ld)", size);
        fclose(file);
        return false;
    }
    rewind(file);
    out.resize(static_cast<size_t>(size));
    const size_t read = fread(out.data(), 1, out.size(), file);
    fclose(file);
    return read == out.size();
}

struct ResponseBuffer {
    std::string data;
};

struct SaveSecretJob {
    std::string secret;
};

void saveSecretJob(void* argument) {
    auto* job = static_cast<SaveSecretJob*>(argument);
    char path[PATH_BUFFER_SIZE];
    if (app_paths_get_user_data_path(APP_ID, EMAIL_PROPERTIES_FILE, path, sizeof(path)) != ERROR_NONE) {
        LOG_W(TAG, "email: could not resolve settings path");
        delete job;
        return;
    }

    Preferences* preferences = preferences_open(path);
    if (preferences == nullptr) {
        LOG_W(TAG, "email: could not open settings");
        delete job;
        return;
    }
    preferences_put_string(preferences, EMAIL_SECRET_KEY, job->secret.c_str());
    preferences_close(preferences);
    delete job;
}

esp_err_t onHttpEvent(esp_http_client_event_t* event) {
    switch (event->event_id) {
        case HTTP_EVENT_ON_CONNECTED:
            LOG_I(TAG, "email: HTTP connected");
            break;
        case HTTP_EVENT_ON_HEADER:
            LOG_I(TAG, "email: HTTP header");
            break;
        case HTTP_EVENT_ON_FINISH:
            LOG_I(TAG, "email: HTTP finished");
            break;
        case HTTP_EVENT_DISCONNECTED:
            LOG_I(TAG, "email: HTTP disconnected");
            break;
        default:
            break;
    }

    auto* buffer = static_cast<ResponseBuffer*>(event->user_data);
    if (event->event_id == HTTP_EVENT_ON_DATA && buffer != nullptr && event->data != nullptr &&
        event->data_len > 0 && buffer->data.size() < 4096) {
        buffer->data.append(static_cast<const char*>(event->data), event->data_len);
    }
    return ESP_OK;
}

} // namespace

EmailSender::~EmailSender() {
    stop();
}

bool EmailSender::loadSecret(char* out, size_t outSize) {
    if (out == nullptr || outSize == 0) return false;
    out[0] = '\0';

    char path[PATH_BUFFER_SIZE];
    if (app_paths_get_user_data_path(APP_ID, EMAIL_PROPERTIES_FILE, path, sizeof(path)) != ERROR_NONE) {
        return false;
    }
    Preferences* preferences = preferences_open(path);
    if (preferences == nullptr) return false;

    const error_t result = preferences_opt_string(preferences, EMAIL_SECRET_KEY, out, outSize);
    preferences_close(preferences);
    return result == ERROR_NONE && out[0] != '\0';
}

bool EmailSender::hasSecret() {
    char secret[160];
    return loadSecret(secret, sizeof(secret));
}

bool EmailSender::saveSecret(const char* secret) {
    if (secret == nullptr) return false;

    auto* job = new SaveSecretJob;
    job->secret = secret;
    if (file_ops_queue(saveSecretJob, job, nullptr) != ERROR_NONE) {
        LOG_E(TAG, "email: failed to queue settings save");
        delete job;
        return false;
    }
    return true;
}

bool EmailSender::send(const std::string& csvPath, const std::string& to, const std::string& subject) {
    if (!taskDone_.load()) {
        state_.store(EmailStatus::Busy);
        return false;
    }

    path_ = csvPath;
    to_ = to;
    subject_ = subject;
    stopRequested_.store(false);
    taskDone_.store(false);
    state_.store(EmailStatus::Sending);

    if (xTaskCreate(taskMain, "celula_email", EMAIL_TASK_STACK, this, EMAIL_TASK_PRIORITY, &task_) != pdPASS) {
        task_ = nullptr;
        taskDone_.store(true);
        state_.store(EmailStatus::Failed);
        LOG_E(TAG, "email: failed to create task");
        return false;
    }
    return true;
}

void EmailSender::taskMain(void* argument) {
    auto* sender = static_cast<EmailSender*>(argument);
    sender->run();
    sender->task_ = nullptr;
    sender->taskDone_.store(true);
    vTaskDelete(nullptr);
}

void EmailSender::run() {
    char secret[160];
    if (!loadSecret(secret, sizeof(secret))) {
        LOG_W(TAG, "email: SHARED_SECRET not configured");
        state_.store(EmailStatus::NoSecret);
        return;
    }
    if (stopRequested_.load()) {
        state_.store(EmailStatus::Failed);
        return;
    }

    // stopRun() queues the last CSV flush through file_ops; give that task a moment to finish
    // before reading the file, and retry if the file is still being created.
    std::string csv;
    bool readOk = false;
    vTaskDelay(pdMS_TO_TICKS(300));
    for (int attempt = 0; attempt < 10 && !readOk; ++attempt) {
        readOk = readFile(path_, csv);
        if (!readOk && !stopRequested_.load()) {
            vTaskDelay(pdMS_TO_TICKS(100));
        }
    }
    if (!readOk) {
        state_.store(EmailStatus::Failed);
        return;
    }

    const std::string encoded = base64Encode(csv);

    cJSON* root = cJSON_CreateObject();
    if (root == nullptr) {
        state_.store(EmailStatus::Failed);
        return;
    }
    cJSON_AddStringToObject(root, "secret", secret);
    cJSON_AddStringToObject(root, "to", to_.c_str());
    cJSON_AddStringToObject(root, "filename", fileNameOf(path_).c_str());
    cJSON_AddStringToObject(root, "subject", subject_.c_str());
    cJSON_AddStringToObject(root, "body", "Segue o CSV do ensaio em anexo.");
    cJSON_AddStringToObject(root, "csvBase64", encoded.c_str());

    char* json = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (json == nullptr) {
        state_.store(EmailStatus::Failed);
        return;
    }

    EmailStatus result = EmailStatus::Failed;
    performRequest(json, result);
    cJSON_free(json);
    state_.store(result);
    if (result == EmailStatus::Sent) {
        LOG_I(TAG, "email: CSV sent to %s", to_.c_str());
    } else {
        LOG_W(TAG, "email: send failed");
    }
}

bool EmailSender::performRequest(const std::string& json, EmailStatus& result) {
    ResponseBuffer response;
    esp_http_client_config_t config {};
    config.url = EMAIL_RELAY_URL;
    config.timeout_ms = HTTP_TIMEOUT_MS;
    config.buffer_size = 2048;
    config.disable_auto_redirect = true;
    config.event_handler = onHttpEvent;
    config.user_data = &response;
#if CONFIG_MBEDTLS_CERTIFICATE_BUNDLE
    config.crt_bundle_attach = esp_crt_bundle_attach;
#else
    LOG_E(TAG, "email: firmware has no certificate bundle");
    result = EmailStatus::Failed;
    return false;
#endif

    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client == nullptr) {
        result = EmailStatus::Failed;
        return false;
    }

    esp_err_t status = esp_http_client_set_method(client, HTTP_METHOD_POST);
    if (status == ESP_OK) {
        status = esp_http_client_set_header(client, "Content-Type", "application/json");
    }
    if (status == ESP_OK) {
        status = esp_http_client_set_post_field(client, json.c_str(), static_cast<int>(json.size()));
    }
    if (status == ESP_OK) {
        status = esp_http_client_perform(client);
    }
    const int httpStatus = esp_http_client_get_status_code(client);
    const int errnoValue = esp_http_client_get_errno(client);
    esp_http_client_cleanup(client);

    LOG_I(TAG, "email: HTTP status %d (transport %s, errno %d)", httpStatus,
          esp_err_to_name(status), errnoValue);

    bool ok = false;
    if (httpStatus >= 300 && httpStatus < 400) {
        // Apps Script answers a POST with 302 to googleusercontent. The POST has already
        // executed (and sent the mail), so a redirect is success for our purposes.
        ok = true;
    } else if (!response.data.empty()) {
        cJSON* responseRoot = cJSON_Parse(response.data.c_str());
        if (responseRoot != nullptr) {
            const cJSON* okItem = cJSON_GetObjectItemCaseSensitive(responseRoot, "ok");
            ok = cJSON_IsTrue(okItem);
            cJSON_Delete(responseRoot);
        }
    }

    result = ok ? EmailStatus::Sent : EmailStatus::Failed;
    return ok;
}

void EmailSender::stop() {
    if (task_ == nullptr) return;
    stopRequested_.store(true);
    for (int i = 0; i < 600 && !taskDone_.load(); ++i) {
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    if (!taskDone_.load()) {
        LOG_W(TAG, "email: task did not stop in time");
    }
    task_ = nullptr;
}

} // namespace celulacarga
