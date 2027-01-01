#include "FirmwareUploadPlugin.h"
#include "WebUIPlugin.h" // OTA_DISPLAY_FIRMWARE
#include <ESPAsyncWebServer.h>
#include <display/core/Controller.h>
#include <display/core/Event.h>
#include <esp_log.h>
#include <esp_task_wdt.h>
#include <sdkconfig.h>

namespace {
constexpr const char *TAG = "FirmwareUpload";
constexpr uint32_t UPLOAD_RX_TIMEOUT_S = 20;      // a browser that went away must not keep the machine in update mode
constexpr uint32_t UPLOAD_WATCHDOG_S = 60;        // flash erases park core 0, see OtaWatchdogRelax in GitHubOTA.cpp
constexpr unsigned long UPLOAD_RESTART_MS = 2000; // lets the reply reach the browser
} // namespace

FirmwareUploadPlugin::FirmwareUploadPlugin() : check(OTA_DISPLAY_FIRMWARE) {}

void FirmwareUploadPlugin::setup(Controller *_controller, PluginManager *_pluginManager) {
    controller = _controller;
    pluginManager = _pluginManager;
    pluginManager->on("webui:server:register",
                      [this](Event const &event) { registerRoutes(event.getPointer<AsyncWebServer>("server")); });
}

// The other plugins expect the update events on the main loop, as GitHubOTA sends them.
void FirmwareUploadPlugin::loop() {
    const bool nowActive = active;
    if (nowActive != announced) {
        announced = nowActive;
        if (nowActive)
            pluginManager->trigger("ota:update:start", "component", String("display"));
        else
            pluginManager->trigger("ota:update:end");
    }
    if (restartRequested && millis() - restartRequestedAt >= UPLOAD_RESTART_MS)
        ESP.restart();
}

void FirmwareUploadPlugin::registerRoutes(AsyncWebServer *server) {
    if (server == nullptr)
        return;
    server->on(
        "/api/firmware", HTTP_POST, [this](AsyncWebServerRequest *request) { handleComplete(request); }, nullptr,
        [this](AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total) {
            handleBody(request, data, len, index, total);
        });
}

String FirmwareUploadPlugin::begin(AsyncWebServerRequest *request, size_t total) {
    // Browsers name the page a request comes from. Without this check any website open on the same network could flash us.
    if (request->hasHeader("Origin") && request->header("Origin") != "http://" + request->host())
        return "Uploads are only accepted from the GaggiMate web page";
    if (restartRequested)
        return "The display is restarting";
    if (controller->isUpdating())
        return "Another update is in progress";
    if (controller->isActive())
        return "The machine is busy";
    partition = esp_ota_get_next_update_partition(nullptr);
    if (partition == nullptr)
        return "No update partition available";
    if (total > partition->size)
        return "The file is too large";
    // Erases sector by sector while writing: erasing everything up front would block the web server task for seconds.
    const esp_err_t err = esp_ota_begin(partition, OTA_WITH_SEQUENTIAL_WRITES, &handle);
    if (err != ESP_OK) {
        handle = 0;
        return String("Could not start the update: ") + esp_err_to_name(err);
    }
    esp_task_wdt_init(UPLOAD_WATCHDOG_S, true);
    expected = total;
    check.reset();
    active = true;
    ESP_LOGI(TAG, "Receiving %u bytes into %s", static_cast<unsigned>(total), partition->label);
    return "";
}

void FirmwareUploadPlugin::fail(const String &message) {
    error = message;
    ESP_LOGE(TAG, "%s", message.c_str());
    if (handle != 0) {
        esp_ota_abort(handle);
        handle = 0;
    }
    if (active) {
        esp_task_wdt_init(CONFIG_ESP_TASK_WDT_TIMEOUT_S, true);
        active = false;
    }
}

void FirmwareUploadPlugin::handleBody(AsyncWebServerRequest *request, const uint8_t *data, size_t len, size_t index,
                                      size_t total) {
    if (index == 0 && current == nullptr) {
        current = request;
        error = "";
        request->onDisconnect([this, request]() {
            if (current != request)
                return;
            current = nullptr;
            fail("The upload was interrupted");
        });
        const String problem = begin(request, total);
        if (!problem.isEmpty())
            fail(problem);
        else
            request->client()->setRxTimeout(UPLOAD_RX_TIMEOUT_S);
    }
    if (request != current || handle == 0)
        return;
    check.feed(data, len);
    if (!check.hasMagic()) {
        fail("This is not a firmware file");
        return;
    }
    const esp_err_t err = esp_ota_write(handle, data, len);
    if (err != ESP_OK)
        fail(String("Writing failed: ") + esp_err_to_name(err));
}

String FirmwareUploadPlugin::finish() {
    if (check.size() != expected)
        return "The upload is incomplete";
    if (!check.isThisBuild())
        return String("Wrong firmware for this display, it needs ") + OTA_DISPLAY_FIRMWARE;
    // A shot can slip in before loop() announces the update; do not restart into the new firmware under it.
    if (controller->isActive())
        return "The machine is busy";
    // Verifies the complete image (header, checksum, appended SHA-256); frees the handle either way.
    esp_err_t err = esp_ota_end(handle);
    handle = 0;
    if (err != ESP_OK)
        return String("The file is damaged: ") + esp_err_to_name(err);
    err = esp_ota_set_boot_partition(partition);
    if (err != ESP_OK)
        return String("Could not activate the firmware: ") + esp_err_to_name(err);
    return "";
}

void FirmwareUploadPlugin::handleComplete(AsyncWebServerRequest *request) {
    if (request != current) {
        request->send(409, "text/plain", current != nullptr ? "Another upload is in progress" : "No firmware received");
        return;
    }
    if (error.isEmpty()) {
        const String problem = finish();
        if (!problem.isEmpty())
            fail(problem);
    }
    current = nullptr;
    if (!error.isEmpty()) {
        request->send(400, "text/plain", error);
        return;
    }
    // Stays active, so nothing can start between now and the restart.
    ESP_LOGI(TAG, "Firmware installed, restarting");
    restartRequestedAt = millis();
    restartRequested = true;
    request->send(200, "application/json", "{}");
}
