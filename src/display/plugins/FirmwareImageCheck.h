#ifndef FIRMWAREIMAGECHECK_H
#define FIRMWAREIMAGECHECK_H

#include <cstddef>
#include <cstdint>

// Checks a firmware image while it streams in. The display, headless and controller builds all target the same chip, so
// the bootloader would happily start the wrong one and leave the display dead until it is flashed over USB. Each display
// build carries the name of its own release asset, which the other builds do not, so that name identifies the image.
class FirmwareImageCheck {
  public:
    static constexpr uint8_t IMAGE_MAGIC = 0xE9;

    // The marker's first character must not appear again in it: a failed match then only ever restarts at its beginning.
    explicit FirmwareImageCheck(const char *marker) : marker(marker) {}

    void reset() {
        matched = 0;
        received = 0;
        magicOk = false;
        found = false;
    }

    void feed(const uint8_t *data, size_t len) {
        if (received == 0 && len > 0)
            magicOk = data[0] == IMAGE_MAGIC;
        received += len;
        for (size_t i = 0; i < len && !found; i++) {
            const char c = static_cast<char>(data[i]);
            if (c != marker[matched])
                matched = 0;
            if (c == marker[matched])
                matched++;
            found = marker[matched] == '\0';
        }
    }

    bool hasMagic() const { return magicOk; }
    bool isThisBuild() const { return magicOk && found; }
    size_t size() const { return received; }

  private:
    const char *marker;
    size_t matched = 0;
    size_t received = 0;
    bool magicOk = false;
    bool found = false;
};

#endif // FIRMWAREIMAGECHECK_H
