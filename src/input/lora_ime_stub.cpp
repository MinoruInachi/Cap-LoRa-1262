// Japanese input disabled at build time (SDL builds, or
// CAP_LORA_JAPANESE_INPUT=OFF): every key passes straight to the app.

#include "input/lora_ime.hpp"

namespace cap_gps {

struct LoraIme::Impl {};

LoraIme::LoraIme()  = default;
LoraIme::~LoraIme() = default;

void LoraIme::start(Callbacks callbacks) { (void)callbacks; }
void LoraIme::stop() {}
void LoraIme::setTextFocus(bool text_active) { (void)text_active; }

bool LoraIme::filterKey(uint16_t code, uint32_t key, bool pressed, uint32_t modifiers)
{
    (void)code;
    (void)key;
    (void)pressed;
    (void)modifiers;
    return false;
}

bool LoraIme::composingMode() const { return false; }
bool LoraIme::supported() { return false; }

}  // namespace cap_gps
