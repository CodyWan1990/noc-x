#pragma once

#include "system/format_units.h"
#include "system/system_monitor_service.h"
#include "ui/palette.h"

#include <algorithm>
#include <chrono>
#include <format>
#include <optional>
#include <string>
#include <string_view>

namespace noctalia::sysmon {

  constexpr float kGraphLineWidth = 0.75F;
  constexpr double kBytesPerMb = 1000.0 * 1000.0;
  constexpr double kFreqFallbackCeilingMhz = 5000.0;

  inline ColorSpec gaugeTrackColor(const ColorSpec& fill) {
    ColorSpec track = fill;
    track.alpha *= 0.3F;
    return track;
  }

  inline double gradientFactor(double value, double activityThreshold, double criticalThreshold) {
    constexpr double kActivityOnset = 0.25;
    const double clampedValue = std::max(value, 0.0);
    const double clampedCritical = std::max(criticalThreshold, 0.0);
    if (clampedCritical <= 0.0 || clampedValue <= 0.0) {
      return 0.0;
    }
    const double clampedActivity = std::clamp(activityThreshold, 0.0, clampedCritical);
    if (clampedValue <= clampedActivity) {
      return 0.0;
    }
    if (clampedValue >= clampedCritical) {
      return 1.0;
    }
    const double t = (clampedValue - clampedActivity) / (clampedCritical - clampedActivity);
    return kActivityOnset + (1.0 - kActivityOnset) * t;
  }

  inline double netRxFromStats(const SystemStats& stats, std::string_view interfaceName) {
    if (interfaceName.empty()) {
      return stats.netRxBytesPerSec;
    }
    if (const auto it = stats.netThroughputByInterface.find(std::string(interfaceName));
        it != stats.netThroughputByInterface.end()) {
      return it->second.rxBytesPerSec;
    }
    return 0.0;
  }

  inline double netTxFromStats(const SystemStats& stats, std::string_view interfaceName) {
    if (interfaceName.empty()) {
      return stats.netTxBytesPerSec;
    }
    if (const auto it = stats.netThroughputByInterface.find(std::string(interfaceName));
        it != stats.netThroughputByInterface.end()) {
      return it->second.txBytesPerSec;
    }
    return 0.0;
  }

  inline double normalizeTemp(double temp, double& tempMin, double& tempMax) {
    tempMin = std::min(tempMin, temp);
    tempMax = std::max(tempMax, temp);
    const double range = tempMax - tempMin;
    return range <= 0.0 ? 0.5 : std::clamp((temp - tempMin) / range, 0.0, 1.0);
  }

  inline double normalizeRate(double value, double& rateMax) {
    rateMax = std::max(rateMax, value);
    return rateMax > 0.0 ? std::clamp(value / rateMax, 0.0, 1.0) : 0.0;
  }

  inline float
  scrollProgressForSample(const SystemMonitorService* monitor, std::chrono::steady_clock::time_point sampledAt) {
    if (sampledAt == std::chrono::steady_clock::time_point{}) {
      return 1.0F;
    }
    const auto sampleInterval = monitor != nullptr ? monitor->historySampleInterval()
                                                   : std::chrono::steady_clock::duration{std::chrono::seconds(1)};
    if (sampleInterval.count() <= 0) {
      return 1.0F;
    }
    const auto elapsed = std::chrono::steady_clock::now() - sampledAt;
    const auto clamped = std::clamp(elapsed, std::chrono::steady_clock::duration::zero(), sampleInterval);
    return std::chrono::duration<float>(clamped).count() / std::chrono::duration<float>(sampleInterval).count();
  }

  template <typename StatEnum>
  inline void retainSensors(SystemMonitorService* monitor, StatEnum stat) {
    if (monitor == nullptr) {
      return;
    }
    if (stat == StatEnum::CpuTemp) {
      monitor->retainCpuTemp();
    } else if (stat == StatEnum::GpuTemp) {
      monitor->retainGpuTemp();
    } else if (stat == StatEnum::GpuUsage) {
      monitor->retainGpuUsage();
    } else if (stat == StatEnum::GpuVram || stat == StatEnum::GpuVramUsed) {
      monitor->retainGpuVram();
    }
  }

  template <typename StatEnum>
  inline void releaseSensors(SystemMonitorService* monitor, StatEnum stat) {
    if (monitor == nullptr) {
      return;
    }
    if (stat == StatEnum::CpuTemp) {
      monitor->releaseCpuTemp();
    } else if (stat == StatEnum::GpuTemp) {
      monitor->releaseGpuTemp();
    } else if (stat == StatEnum::GpuUsage) {
      monitor->releaseGpuUsage();
    } else if (stat == StatEnum::GpuVram || stat == StatEnum::GpuVramUsed) {
      monitor->releaseGpuVram();
    }
  }

  template <typename StatEnum>
  inline double normalizedCommonStat(
      StatEnum stat, const SystemStats& stats, double& tempMin, double& tempMax, std::string_view networkInterface,
      bool requireCpuTempAvailable
  ) {
    switch (stat) {
    case StatEnum::CpuUsage:
      return stats.cpuUsagePercent / 100.0;
    case StatEnum::CpuTemp:
      if ((!requireCpuTempAvailable || stats.cpuTempAvailable) && stats.cpuTempC.has_value()) {
        return normalizeTemp(*stats.cpuTempC, tempMin, tempMax);
      }
      return 0.0;
    case StatEnum::CpuFreq: {
      const double maxF = stats.cpuMaxFreqMhz.value_or(0.0);
      return stats.cpuFreqAvailable
          ? std::clamp(stats.cpuFreqMhz / (maxF > 0.0 ? maxF : kFreqFallbackCeilingMhz), 0.0, 1.0)
          : 0.0;
    }
    case StatEnum::GpuTemp:
      return stats.gpuTempC.has_value() ? normalizeTemp(*stats.gpuTempC, tempMin, tempMax) : 0.0;
    case StatEnum::GpuUsage:
      return stats.gpuUsagePercent.has_value() ? *stats.gpuUsagePercent / 100.0 : 0.0;
    case StatEnum::GpuVram:
    case StatEnum::GpuVramUsed:
      if (stats.gpuVramUsedBytes.has_value() && stats.gpuVramTotalBytes.has_value() && *stats.gpuVramTotalBytes > 0) {
        return static_cast<double>(*stats.gpuVramUsedBytes) / static_cast<double>(*stats.gpuVramTotalBytes);
      }
      return 0.0;
    case StatEnum::RamPct:
      return stats.ramUsagePercent / 100.0;
    case StatEnum::SwapPct:
      return stats.swapTotalMb > 0 ? static_cast<double>(stats.swapUsedMb) / static_cast<double>(stats.swapTotalMb)
                                   : 0.0;
    case StatEnum::NetRx:
      return normalizeRate(netRxFromStats(stats, networkInterface), tempMax);
    case StatEnum::NetTx:
      return normalizeRate(netTxFromStats(stats, networkInterface), tempMax);
    default:
      return 0.0;
    }
  }

  template <typename StatEnum>
  inline std::optional<std::string> formatCommonStat(
      StatEnum stat, const SystemStats& stats, bool requireCpuTempAvailable, double netRxBps, double netTxBps,
      FormatUnits::DecimalByteRateUnit netUnit, FormatUnits::ByteRateLabelStyle netStyle, int netDecimals
  ) {
    switch (stat) {
    case StatEnum::CpuUsage:
      return std::format("{:.0F}%", stats.cpuUsagePercent);
    case StatEnum::CpuTemp:
      if ((!requireCpuTempAvailable || stats.cpuTempAvailable) && stats.cpuTempC.has_value()) {
        return std::format("{:.0F}°C", *stats.cpuTempC);
      }
      return std::nullopt;
    case StatEnum::CpuFreq:
      if (stats.cpuFreqAvailable) {
        return std::format("{:.1f} GHz", stats.cpuFreqMhz / 1000.0);
      }
      return std::nullopt;
    case StatEnum::GpuTemp:
      return stats.gpuTempC.has_value() ? std::optional<std::string>(std::format("{:.0F}°C", *stats.gpuTempC))
                                        : std::nullopt;
    case StatEnum::GpuUsage:
      return stats.gpuUsagePercent.has_value()
          ? std::optional<std::string>(std::format("{:.0F}%", *stats.gpuUsagePercent))
          : std::nullopt;
    case StatEnum::GpuVram:
      if (stats.gpuVramUsedBytes.has_value() && stats.gpuVramTotalBytes.has_value() && *stats.gpuVramTotalBytes > 0) {
        return std::format(
            "{:.0F}%",
            100.0 * static_cast<double>(*stats.gpuVramUsedBytes) / static_cast<double>(*stats.gpuVramTotalBytes)
        );
      }
      return std::nullopt;
    case StatEnum::GpuVramUsed:
      return stats.gpuVramUsedBytes.has_value()
          ? std::optional<std::string>(FormatUnits::formatBinaryBytesAsGib(*stats.gpuVramUsedBytes))
          : std::nullopt;
    case StatEnum::RamPct:
      return std::format("{:.0F}%", stats.ramUsagePercent);
    case StatEnum::SwapPct:
      if (stats.swapTotalMb > 0) {
        return std::format(
            "{:.0F}%", 100.0 * static_cast<double>(stats.swapUsedMb) / static_cast<double>(stats.swapTotalMb)
        );
      }
      return std::nullopt;
    case StatEnum::NetRx:
      return FormatUnits::formatDecimalBytesPerSecond(netRxBps, netUnit, netStyle, netDecimals);
    case StatEnum::NetTx:
      return FormatUnits::formatDecimalBytesPerSecond(netTxBps, netUnit, netStyle, netDecimals);
    default:
      return std::nullopt;
    }
  }

} // namespace noctalia::sysmon
