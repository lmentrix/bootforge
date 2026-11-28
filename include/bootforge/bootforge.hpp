// SPDX-License-Identifier: MIT
//
// BootForge — umbrella header for the core library.
#pragma once

#include <bootforge/block_device.hpp>
#include <bootforge/drives.hpp>
#include <bootforge/error.hpp>
#include <bootforge/fat32.hpp>
#include <bootforge/hash.hpp>
#include <bootforge/image.hpp>
#include <bootforge/image_source.hpp>
#include <bootforge/operations.hpp>
#include <bootforge/partition.hpp>
#include <bootforge/util.hpp>

namespace bf {
/// Library version, e.g. "0.1.0".
inline constexpr const char* version = BOOTFORGE_VERSION;
} // namespace bf
