#pragma once

#include <vector>

#include "lir/lir.hpp"

#include <algorithm>
#include <concepts>
#include <iterator>
#include <set>
#include <utility>
#include <vector>

namespace lir {

struct LivenessInfo {
  std::set<Register, RegisterLess> liveIn;
  std::set<Register, RegisterLess> liveOut;
};

class LivenessAnalysis final {
public:
  using Result = std::vector<LivenessInfo>;

  template <std::bidirectional_iterator Iterator>
  Result run(Iterator first, Iterator last,
             const std::set<Register, RegisterLess> &liveExit) const {
    Result result;
    while (first != last) {
      const auto &entry = *--last;
      const auto &instruction = [&]() -> const auto & {
        if constexpr (requires { entry.instruction(); }) {
          return entry.instruction();
        } else {
          return entry;
        }
      }();
      const auto &liveOut = result.empty() ? liveExit : result.back().liveIn;
      LivenessInfo info{liveOut, liveOut};
      for (Register reg : instruction.defs()) {
        info.liveIn.erase(reg);
      }
      info.liveIn.merge(instruction.uses());
      result.push_back(std::move(info));
    }
    std::reverse(result.begin(), result.end());
    return result;
  }
};

} // namespace lir
