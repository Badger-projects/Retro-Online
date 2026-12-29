// Tiny JSON-backed translation table.
//
// The translation file is a JSON object of language code -> { key: text }:
//   { "es": { "key": "texto", ... }, "en": { "key": "text", ... } }
// Adding a language only needs a new top-level object. Files loaded later merge
// over earlier ones, so a file on the SD card can add languages or override
// individual strings without rebuilding the app.
#pragma once

#include <string>
#include <vector>

namespace i18n {

// Loads and merges a JSON translation file. Returns false if it cannot be read
// or parsed (existing strings are kept).
bool load_file(const std::string& path);

// Removes every loaded language (used at startup before loading the files).
void reset();

void set_language(const std::string& code);
const std::string& language();
bool has_language(const std::string& code);

// Language codes in the order they were first seen in the JSON files.
std::vector<std::string> languages();
// Human readable name ("language.name.<code>" translated in that language),
// falling back to the upper-case code.
std::string language_name(const std::string& code);

// Returns the translation of key for the current language. Falls back to
// Spanish ("es"), then to English ("en"), then to the key itself.
// The returned pointer stays valid.
const char* tr(const char* key);

// printf-style formatting using the translated format string.
std::string trf(const char* key, ...);

}  // namespace i18n
