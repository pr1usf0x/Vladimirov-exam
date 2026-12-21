#include "lir/assembly_printer.hpp"
#include "lir/instruction_storage.hpp"
#include "lir/liveness_analysis.hpp"
#include "lir/targets.hpp"

#include <array>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>

namespace {

using namespace lir;

template <typename ISA>
std::string formatRegisters(const std::set<Register, RegisterLess> &registers) {
  std::ostringstream out;
  out << '{';
  std::string_view separator;
  for (Register reg : registers) {
    out << separator << registerName<ISA>(reg);
    separator = ", ";
  }
  out << '}';
  return out.str();
}

template <typename ISA, std::size_t N>
void demonstrate(std::string_view name, std::array<Instruction<ISA>, N> input,
                 const std::set<Register, RegisterLess> &liveExit) {
  InstructionArena<ISA> arena;
  InstructionList<ISA> instructions;
  for (auto &instruction : input) {
    instructions.push_back(arena.create(std::move(instruction)));
  }
  const auto liveness = LivenessAnalysis{}.run(instructions.cbegin(),
                                                instructions.cend(), liveExit);

  std::cout << "Architecture: " << name << "\n\nAssembly:\n";
  for (const auto &node : instructions) {
    writeAssembly(std::cout << "    ", node.instruction()) << '\n';
  }

  std::cout << "\nLive exit: " << formatRegisters<ISA>(liveExit) << "\n\n";
  const auto row = [](std::string_view instruction, std::string_view use,
                      std::string_view def, std::string_view liveIn,
                      std::string_view liveOut) {
    std::cout << std::left << std::setw(20) << instruction
              << std::setw(14) << use << std::setw(9) << def
              << std::setw(14) << liveIn << liveOut << '\n';
  };
  row("Instruction", "Use", "Def", "LiveIn", "LiveOut");
  std::cout << std::string(65, '-') << '\n';
  auto info = liveness.begin();
  for (const auto &node : instructions) {
    const auto &instruction = node.instruction();
    std::ostringstream assembly;
    writeAssembly(assembly, instruction);
    row(assembly.str(), formatRegisters<ISA>(instruction.uses()),
        formatRegisters<ISA>(instruction.defs()),
        formatRegisters<ISA>(info->liveIn), formatRegisters<ISA>(info->liveOut));
    ++info;
  }
  std::cout << '\n';
}

} // namespace

int main() {
  demonstrate("x86-64", std::array{
    x86::mov(x86::RAX, 10),
    x86::mov(x86::RBX, 20),
    x86::add(x86::RAX, x86::RBX),
    x86::mov(x86::RCX, x86::RAX),
  }, {x86::RCX});

  demonstrate("AArch64", std::array{
    aarch64::mov(aarch64::X1, 10),
    aarch64::mov(aarch64::X2, 20),
    aarch64::add(aarch64::X3, aarch64::X1, aarch64::X2),
    aarch64::mov(aarch64::X4, aarch64::X3),
  }, {aarch64::X4});

  demonstrate("RISC-V RV64", std::array{
    riscv::li(riscv::X1, 10),
    riscv::li(riscv::X2, 20),
    riscv::add(riscv::X3, riscv::X1, riscv::X2),
    riscv::mv(riscv::X4, riscv::X3),
  }, {riscv::X4});
}
