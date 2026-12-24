// The options of RustDesk, with the meaning the Android app gives them.
#pragma once
#include <string>

namespace core::options {
/// What an option says: most are on unless they say N.
bool toBool(const std::string &key, const std::string &value);
std::string fromBool(const std::string &key, bool on);

// Kept by the service and shared with it.
std::string get(const std::string &key);
void set(const std::string &key, const std::string &value);
bool on(const std::string &key);
void turn(const std::string &key, bool on);

// Kept by the interface.
std::string local(const std::string &key);
void setLocal(const std::string &key, const std::string &value);
bool localOn(const std::string &key);
void turnLocal(const std::string &key, bool on);

// What new sessions start with.
std::string preset(const std::string &key);
void setPreset(const std::string &key, const std::string &value);

/// An option set by whoever made a custom build, which cannot be changed.
bool fixed(const std::string &key);
/// An option built into the program (hidden settings and the like).
std::string built(const std::string &key);
}  // namespace core::options
