#pragma once

#include <sdbus-c++/sdbus-c++.h>

#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace noctalia::dbus {

  template <typename T> std::optional<T> tryGet(const sdbus::Variant& variant) {
    if (!variant.containsValueOfType<T>()) {
      return std::nullopt;
    }
    return variant.get<T>();
  }

  template <typename T>
  std::optional<T> propGet(const std::map<std::string, sdbus::Variant>& props, std::string_view key) {
    const auto it = props.find(std::string(key));
    if (it == props.end()) {
      return std::nullopt;
    }
    return tryGet<T>(it->second);
  }

  template <typename T>
  T propOr(const std::map<std::string, sdbus::Variant>& props, std::string_view key, T fallback = {}) {
    if (auto value = propGet<T>(props, key)) {
      return std::move(*value);
    }
    return fallback;
  }

  template <typename T>
  bool readProp(const std::map<std::string, sdbus::Variant>& props, std::string_view key, T& out) {
    if (auto value = propGet<T>(props, key)) {
      out = std::move(*value);
      return true;
    }
    return false;
  }

  inline std::int64_t propInt64Or(
      const std::map<std::string, sdbus::Variant>& props, std::string_view key, std::int64_t fallback = 0
  ) {
    const auto it = props.find(std::string(key));
    if (it == props.end()) {
      return fallback;
    }
    const auto& v = it->second;
    if (v.containsValueOfType<std::int64_t>()) {
      return v.get<std::int64_t>();
    }
    if (v.containsValueOfType<std::uint64_t>()) {
      const auto u = v.get<std::uint64_t>();
      return u > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())
          ? std::numeric_limits<std::int64_t>::max()
          : static_cast<std::int64_t>(u);
    }
    if (v.containsValueOfType<std::int32_t>()) {
      return static_cast<std::int64_t>(v.get<std::int32_t>());
    }
    if (v.containsValueOfType<std::uint32_t>()) {
      return static_cast<std::int64_t>(v.get<std::uint32_t>());
    }
    return fallback;
  }

  inline std::string propObjectPathOr(const std::map<std::string, sdbus::Variant>& props, std::string_view key) {
    const auto it = props.find(std::string(key));
    if (it == props.end()) {
      return {};
    }
    const auto& v = it->second;
    if (v.containsValueOfType<sdbus::ObjectPath>()) {
      return v.get<sdbus::ObjectPath>();
    }
    if (v.containsValueOfType<std::string>()) {
      return v.get<std::string>();
    }
    return {};
  }

  template <typename T>
  std::optional<T> getOptionalProperty(sdbus::IProxy& proxy, std::string_view iface, std::string_view propertyName) {
    try {
      const sdbus::Variant value = proxy.getProperty(propertyName).onInterface(iface);
      return tryGet<T>(value);
    } catch (const sdbus::Error&) {
      return std::nullopt;
    }
  }

  template <typename T>
  T getPropertyOr(sdbus::IProxy& proxy, std::string_view iface, std::string_view propertyName, T fallback = {}) {
    if (auto value = getOptionalProperty<T>(proxy, iface, propertyName)) {
      return std::move(*value);
    }
    return fallback;
  }

  inline std::map<std::string, sdbus::Variant> getAllProperties(sdbus::IProxy& proxy, std::string_view iface) {
    std::map<std::string, sdbus::Variant> props;
    try {
      proxy.callMethod("GetAll")
          .onInterface("org.freedesktop.DBus.Properties")
          .withArguments(std::string(iface))
          .storeResultsTo(props);
    } catch (const sdbus::Error&) {
    }
    return props;
  }

} // namespace noctalia::dbus
