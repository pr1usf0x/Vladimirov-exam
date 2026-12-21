#pragma once

#include "lir/lir.hpp"

#include <charconv>
#include <limits>
#include <ostream>

namespace lir {

template <typename ISA>
std::string_view registerName(Register reg) {
  if (reg.architecture() != ISA::id) {
    throw std::invalid_argument("register belongs to another architecture");
  }
  return ISA::registerDescriptors.at(static_cast<std::size_t>(reg.id())).name();
}

template <typename ISA>
std::ostream &writeAssembly(std::ostream &out, const Instruction<ISA> &instruction) {
  out << instruction.metadata().mnemonic();
  std::string_view separator = " ";
  for (const Operand &operand : instruction.operands()) {
    out << separator;
    if (operand.isRegister()) {
      out << registerName<ISA>(operand.getRegister());
    } else {
      // One digit beyond digits10, plus the sign. Decimal regardless of stream flags.
      char number[std::numeric_limits<Operand::Immediate>::digits10 + 2];
      const auto end = std::to_chars(number, number + sizeof(number),
                                     operand.getImmediate()).ptr;
      out << ISA::immediatePrefix;
      out.write(number, end - number);
    }
    separator = ", ";
  }
  return out;
}

} // namespace lir
