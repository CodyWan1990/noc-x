#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

std::string cpuModelName();
std::string gpuLabel();
std::string memoryTotalLabel();
std::string compositorLabel();

std::optional<std::string> compositorVersionLine(std::function<void()> onResolved);

// Mount points of physical (block-device backed) filesystems, deduped by backing device and sorted
// so the root filesystem comes first. Excludes pseudo filesystems, snap/loop images, boot and EFI.
std::vector<std::string> physicalDiskMountPoints();

// "total GB (NN%)" for the filesystem containing the given mount point.
std::string diskUsageLabel(const std::string& mountPoint);
