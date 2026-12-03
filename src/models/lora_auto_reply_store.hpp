#pragma once

#include "models/lora_auto_reply.hpp"

#include <string>

namespace lora_auto_reply {

// Stored as "auto-reply" next to the nickname and radio settings.
Preferences load_preferences();
bool save_preferences(const Preferences& preferences, std::string& error);

}  // namespace lora_auto_reply
