#include "Options.h"

#include "Backend.h"

namespace core::options {
namespace {
bool starts(const std::string &s, const char *with) { return s.rfind(with, 0) == 0; }
bool offByDefault(const std::string &key) {
  return starts(key, "allow-") || key == "stop-service" || key == "direct-server" || key == "force-always-relay";
}
std::string asText(const json &v) { return v.is_string() ? v.get<std::string>() : std::string(); }
bool custom() {
  static const bool c = call("is_custom_client") == true;
  return c;
}
}  // namespace

bool toBool(const std::string &key, const std::string &value) {
  return offByDefault(key) ? value == "Y" : value != "N";
}

std::string fromBool(const std::string &key, bool on) {
  // Upstream writes nothing for the default, except in a custom build.
  if (starts(key, "enable-") && key != "enable-udp-punch" && key != "enable-ipv6-punch" && key != "enable-webrtc")
    return on ? (custom() ? "Y" : "") : "N";
  if (offByDefault(key)) return on ? "Y" : (custom() ? "N" : "");
  return on ? "Y" : "N";
}

std::string get(const std::string &key) { return asText(call("main_get_option_sync", key)); }
void set(const std::string &key, const std::string &value) { call("main_set_option", key, value); }
bool on(const std::string &key) { return toBool(key, get(key)); }
void turn(const std::string &key, bool on) { set(key, fromBool(key, on)); }

std::string local(const std::string &key) { return asText(call("main_get_local_option", key)); }
void setLocal(const std::string &key, const std::string &value) { call("main_set_local_option", key, value); }
bool localOn(const std::string &key) { return toBool(key, local(key)); }
void turnLocal(const std::string &key, bool on) { setLocal(key, fromBool(key, on)); }

std::string preset(const std::string &key) { return asText(call("main_get_user_default_option", key)); }
void setPreset(const std::string &key, const std::string &value) { call("main_set_user_default_option", key, value); }

bool fixed(const std::string &key) { return call("main_is_option_fixed", key) == true; }
std::string built(const std::string &key) { return asText(call("main_get_buildin_option", key)); }
}  // namespace core::options
