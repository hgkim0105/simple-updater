#pragma once

#include <cstdint>

namespace updater {

inline constexpr std::uint64_t kFullReplaceMax = 256 * 1024;
inline constexpr double kDeltaWasteRatio = 0.90;
inline constexpr double kChainVsFullRatio = 0.70;
inline constexpr int kMaxChainHops = 5;

}  // namespace updater
