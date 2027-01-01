#ifndef FIRMWAREUPLOADPLUGIN_H
#define FIRMWAREUPLOADPLUGIN_H

#include "FirmwareImageCheck.h"
#include <Arduino.h>
#include <atomic>
#include <display/core/Plugin.h>
#include <esp_ota_ops.h>

class AsyncWebServer;
class AsyncWebServerRequest;

// Installs a display firmware image sent by the browser: POST /api/firmware with the raw .bin as the body. The image goes
// to the inactive app partition and only becomes the boot image once it is complete and verified.
class FirmwareUploadPlugin : public Plugin {
  public:
    FirmwareUploadPlugin();
    void setup(Controller *controller, PluginManager *pluginManager) override;
    void loop() override;

  private:
    void registerRoutes(AsyncWebServer *server);
    void handleBody(AsyncWebServerRequest *request, const uint8_t *data, size_t len, size_t index, size_t total);
    void handleComplete(AsyncWebServerRequest *request);
    String begin(AsyncWebServerRequest *request, size_t total);
    String finish();
    void fail(const String &message);

    Controller *controller = nullptr;
    PluginManager *pluginManager = nullptr;

    // Only touched on the web server task
    AsyncWebServerRequest *current = nullptr;
    const esp_partition_t *partition = nullptr;
    esp_ota_handle_t handle = 0;
    size_t expected = 0;
    String error;
    FirmwareImageCheck check;

    // Set on the web server task, read by loop()
    std::atomic<bool> active{false};
    std::atomic<bool> restartRequested{false};
    std::atomic<unsigned long> restartRequestedAt{0};

    bool announced = false; // loop() only: the last state sent out as an ota:update event
};

#endif // FIRMWAREUPLOADPLUGIN_H
