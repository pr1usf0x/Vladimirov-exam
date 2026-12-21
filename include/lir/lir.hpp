#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <set>
#include <span>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace lir {

enum class ArchitectureId : std::uint32_t {};
enum class RegisterId : std::uint32_t {};

class Register final {
public:
  constexpr Register(ArchitectureId architecture, RegisterId id) noexcept
      : architecture_(architecture), id_(id) {}

  constexpr ArchitectureId architecture() const noexcept {
    return architecture_;
  }
  constexpr RegisterId id() const noexcept { return id_; }
  constexpr bool operator==(const Register &) const noexcept = default;

private:
  ArchitectureId architecture_;
  RegisterId id_;
};

struct RegisterLess {
  constexpr bool operator()(Register left, Register right) const noexcept {
    if (left.architecture() != right.architecture()) {
      return left.architecture() < right.architecture();
    }
    return left.id() < right.id();
  }
};

// Descriptor names and ranges borrow storage that must outlive the descriptors.
class RegisterDesc final {
public:
  constexpr RegisterDesc(std::string_view name, std::uint32_t bits)
      : name_(name), bits_(bits) {
    if (name.empty() || bits == 0) {
      throw std::invalid_argument("invalid register metadata");
    }
  }

  RegisterDesc(const RegisterDesc &) = delete;

  constexpr std::string_view name() const noexcept { return name_; }
  constexpr std::uint32_t bits() const noexcept { return bits_; }

private:
  const std::string_view name_;
  const std::uint32_t bits_;
};

class RegisterClass final {
public:
  constexpr RegisterClass(ArchitectureId architecture, std::string_view name,
                          std::span<const Register> members)
      : architecture_(architecture), name_(name), members_(members) {
    if (name.empty() || members.empty()) {
      throw std::invalid_argument("a register class requires a name and members");
    }
    if (!std::all_of(members.begin(), members.end(), [architecture](Register reg) {
          return reg.architecture() == architecture;
        })) {
      throw std::invalid_argument("foreign register in register class");
    }
  }

  RegisterClass(const RegisterClass &) = delete;

  constexpr ArchitectureId architecture() const noexcept {
    return architecture_;
  }
  constexpr std::string_view name() const noexcept { return name_; }
  constexpr std::span<const Register> members() const noexcept {
    return members_;
  }

  constexpr bool contains(Register reg) const noexcept {
    return std::find(members_.begin(), members_.end(), reg) != members_.end();
  }

private:
  const ArchitectureId architecture_;
  const std::string_view name_;
  const std::span<const Register> members_;
};

class Operand final {
public:
  using Immediate = std::int64_t;
  enum class Kind { Register, Immediate };

  constexpr explicit Operand(Register reg) noexcept : value_(reg) {}
  constexpr explicit Operand(Immediate imm) noexcept : value_(imm) {}

  constexpr Kind kind() const noexcept {
    return isRegister() ? Kind::Register : Kind::Immediate;
  }

  constexpr bool isRegister() const noexcept {
    return std::holds_alternative<Register>(value_);
  }

  constexpr bool isImmediate() const noexcept { return !isRegister(); }
  constexpr Register getRegister() const { return std::get<Register>(value_); }
  constexpr Immediate getImmediate() const { return std::get<Immediate>(value_); }

private:
  std::variant<Register, Immediate> value_;
};

class OperandDesc final {
public:
  enum class Access : std::uint8_t {
    None = 0b00,
    Read = 0b01,
    Write = 0b10,
    ReadWrite = 0b11
  };

  OperandDesc(const OperandDesc &) = delete;

  static constexpr OperandDesc reg(const RegisterClass &regClass,
                                  Access access) {
    if (access != Access::Read && access != Access::Write &&
        access != Access::ReadWrite) {
      throw std::invalid_argument("invalid register operand access");
    }
    return OperandDesc{&regClass, access};
  }

  static OperandDesc reg(const RegisterClass &&, Access) = delete;

  static constexpr OperandDesc imm() noexcept {
    return OperandDesc{nullptr, Access::None};
  }

  constexpr Operand::Kind kind() const noexcept {
    return registerClass_ ? Operand::Kind::Register : Operand::Kind::Immediate;
  }

  constexpr const RegisterClass *registerClass() const noexcept {
    return registerClass_;
  }
  constexpr Access access() const noexcept { return access_; }

  constexpr bool reads() const noexcept {
    return (static_cast<std::uint8_t>(access_) &
            static_cast<std::uint8_t>(Access::Read)) != 0;
  }

  constexpr bool writes() const noexcept {
    return (static_cast<std::uint8_t>(access_) &
            static_cast<std::uint8_t>(Access::Write)) != 0;
  }

  constexpr bool accepts(const Operand &operand) const noexcept {
    return kind() == operand.kind() &&
           (!registerClass_ || registerClass_->contains(operand.getRegister()));
  }

private:
  constexpr OperandDesc(const RegisterClass *regClass, Access access) noexcept
      : registerClass_(regClass), access_(access) {}

  const RegisterClass *const registerClass_;
  const Access access_;
};

// Names and operand ranges borrow storage, normally from the static ISA tables.
class OpcodeMetadata final {
public:
  constexpr OpcodeMetadata(ArchitectureId architecture,
                           std::string_view mnemonic,
                           std::span<const OperandDesc> operands,
                           std::span<const Register> implicitDefs = {})
      : mnemonic_(mnemonic), operands_(operands), implicitDefs_(implicitDefs) {
    if (mnemonic.empty()) {
      throw std::invalid_argument("instruction mnemonic is empty");
    }
    if (!std::all_of(operands.begin(), operands.end(),
                     [architecture](const OperandDesc &operand) {
                       const auto *regClass = operand.registerClass();
                       return !regClass || regClass->architecture() == architecture;
                     })) {
      throw std::invalid_argument("foreign register class in opcode metadata");
    }
    const auto belongsToArchitecture = [architecture](Register reg) {
      return reg.architecture() == architecture;
    };
    if (!std::all_of(implicitDefs.begin(), implicitDefs.end(), belongsToArchitecture)) {
      throw std::invalid_argument("foreign implicit register in opcode metadata");
    }
  }

  constexpr std::string_view mnemonic() const noexcept { return mnemonic_; }
  constexpr std::span<const OperandDesc> operands() const noexcept {
    return operands_;
  }
  constexpr std::span<const Register> implicitDefs() const noexcept {
    return implicitDefs_;
  }

  constexpr bool accepts(std::span<const Operand> operands) const noexcept {
    if (operands.size() != operands_.size()) {
      return false;
    }
    for (std::size_t index = 0; index < operands.size(); ++index) {
      const Operand &operand = operands[index];
      if (!operands_[index].accepts(operand)) {
        return false;
      }
    }
    return true;
  }

private:
  const std::string_view mnemonic_;
  const std::span<const OperandDesc> operands_;
  const std::span<const Register> implicitDefs_;
};

template <typename ISA>
class Instruction final {
public:
  using Architecture = ISA;
  using Opcode = typename ISA::Opcode;

  Instruction(Opcode opcode, std::vector<Operand> operands)
      : opcode_(opcode), operands_(std::move(operands)) {
    if (static_cast<std::size_t>(opcode_) >= ISA::metadata.size()) {
      throw std::out_of_range("invalid instruction opcode");
    }
    if (!metadata().accepts(operands_)) {
      throw std::invalid_argument("operands do not match instruction metadata");
    }
  }

  Instruction(const Instruction &) = default;
  Instruction(Instruction &&) noexcept = default;
  Instruction &operator=(Instruction &&) noexcept = default;

  Instruction &operator=(const Instruction &other) {
    if (this != &other) {
      Instruction copy(other);
      *this = std::move(copy);
    }
    return *this;
  }

  ~Instruction() = default;

  static constexpr ArchitectureId architecture() noexcept { return ISA::id; }
  Opcode opcode() const noexcept { return opcode_; }
  const OpcodeMetadata &metadata() const noexcept {
    return ISA::metadata[static_cast<std::size_t>(opcode_)];
  }
  // The view borrows the instruction's operand storage.
  std::span<const Operand> operands() const & noexcept { return operands_; }
  std::span<const Operand> operands() const && = delete;

  std::set<Register, RegisterLess> uses() const {
    return registersWithAccess({}, &OperandDesc::reads);
  }

  std::set<Register, RegisterLess> defs() const {
    return registersWithAccess(metadata().implicitDefs(), &OperandDesc::writes);
  }

private:
  std::set<Register, RegisterLess> registersWithAccess(
      std::span<const Register> implicit,
      bool (OperandDesc::*hasAccess)() const noexcept) const {
    std::set<Register, RegisterLess> registers(implicit.begin(), implicit.end());
    const auto operandDescs = metadata().operands();
    for (std::size_t index = 0; index < operands_.size(); ++index) {
      const auto &operand = operands_[index];
      if (operand.isRegister() && (operandDescs[index].*hasAccess)()) {
        registers.insert(operand.getRegister());
      }
    }
    return registers;
  }

  Opcode opcode_;
  std::vector<Operand> operands_;
};

} // namespace lir
