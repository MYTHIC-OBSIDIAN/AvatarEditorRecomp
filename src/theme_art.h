// Recolours the editor's menu package (the MEDIA resource, an XUIZ archive) in memory. Knows nothing of the guest.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace ae::theme {

// How the menus' lime green is turned into the theme's colour. Identity leaves every image as it is.
struct Colour {
  float hue = 0.0f;         // degrees the hue turns
  float saturation = 1.0f;  // multipliers
  float value = 1.0f;
  bool identity() const { return hue == 0.0f && saturation == 1.0f && value == 1.0f; }
};

struct Preset {
  const char* name;
  uint32_t rgb;  // what the lime green becomes; 0 for the original look
};

// The built-in themes in the order the key cycles them; the first is the original look.
const std::vector<Preset>& Presets();

// Colour from an accent as 0xRRGGBB.
Colour FromAccent(uint32_t rgb);

// "#RRGGBB" or "RRGGBB"; false for anything else.
bool ParseHex(std::string_view text, uint32_t& rgb);

// A copy of the package with its images and layout colours in the theme's colour, and background.jpg replaced by the
// given image file (PNG, JPEG, BMP or TGA bytes; empty keeps the original). Entries that cannot be decoded stay as
// they are. Empty when the package is not an archive this understands.
std::vector<uint8_t> BuildPackage(const uint8_t* package, size_t size, const Colour& colour,
                                  const std::vector<uint8_t>& background);

}  // namespace ae::theme
