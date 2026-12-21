#include "lir/targets.hpp"

#include <gtest/gtest.h>

#include <array>
#include <limits>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace {

using namespace lir;
using Access = OperandDesc::Access;

static_assert(std::is_trivially_copyable_v<Register>);
static_assert(!std::is_constructible_v<Register, ArchitectureId, int>);

template<class T>
constexpr bool hasOnlyDeclaredConstructors =
    !std::is_default_constructible_v<T> &&
    !std::is_copy_constructible_v<T> &&
    !std::is_move_constructible_v<T>;

static_assert(hasOnlyDeclaredConstructors<RegisterDesc>);
static_assert(hasOnlyDeclaredConstructors<RegisterClass>);
static_assert(hasOnlyDeclaredConstructors<OperandDesc>);
static_assert(!std::is_constructible_v<OperandDesc, const RegisterClass*, Access>);
template <typename ISA>
constexpr const OpcodeMetadata& metadata(typename ISA::Opcode opcode) {
    return ISA::metadata[static_cast<std::size_t>(opcode)];
}

static_assert(X86_64::id == x86::architecture);
static_assert(AArch64::id == aarch64::architecture);
static_assert(RISCV64::id == riscv64::architecture);
static_assert(metadata<X86_64>(x86::Opcode::ADD64rr).operands().size() == 2);
static_assert(metadata<AArch64>(aarch64::Opcode::ADD64rr).operands().size() == 3);
static_assert(metadata<RISCV64>(riscv64::Opcode::LI64ri).operands()[1].kind() == Operand::Kind::Immediate);

template<class T>
concept CanMakeRegisterOperandDesc = requires(T&& regClass) {
    OperandDesc::reg(std::forward<T>(regClass), Access::Read);
};

static_assert(CanMakeRegisterOperandDesc<const RegisterClass&>);
static_assert(!CanMakeRegisterOperandDesc<RegisterClass>);
static_assert(!CanMakeRegisterOperandDesc<const RegisterClass>);

inline constexpr std::array onlyRaxMembers{x86::RAX};
inline constexpr RegisterClass onlyRax{x86::architecture, "OnlyRax", onlyRaxMembers};
inline constexpr std::array restrictedOperands{OperandDesc::reg(onlyRax, Access::Write)};
inline constexpr OpcodeMetadata restricted{x86::architecture, "restricted", restrictedOperands};
struct EmptyTestISA {
    static constexpr auto id = X86_64::id;
    enum class Opcode { Empty };
    static constexpr std::array metadata{OpcodeMetadata{id, "empty", {}}};
};

TEST(Lir, RegistersAndOperands) {
    EXPECT_EQ((Register{x86::architecture, x86::RAX.id()}), x86::RAX);
    EXPECT_NE(x86::RAX, x86::RBX);
    EXPECT_EQ(x86::RAX.id(), aarch64::X0.id());
    EXPECT_EQ(aarch64::X0.id(), riscv64::X5.id());
    EXPECT_TRUE(x86::RAX != aarch64::X0 && aarch64::X0 != riscv64::X5);

    EXPECT_TRUE(x86::GPR64.contains(x86::RAX) && onlyRax.contains(x86::RAX));
    EXPECT_TRUE(!onlyRax.contains(x86::RBX) && !x86::GPR64.contains(aarch64::X0));
    EXPECT_EQ(x86::registerDescriptors[static_cast<std::size_t>(x86::RAX.id())].name(), "rax");
    EXPECT_EQ(x86::registerDescriptors.front().bits(), 64);
    EXPECT_TRUE(x86::registerClasses.front() == &x86::GPR64);

    constexpr auto minimum = std::numeric_limits<Operand::Immediate>::min();
    const Operand reg{x86::RBX};
    const Operand imm{minimum};
    EXPECT_TRUE(reg.kind() == Operand::Kind::Register && reg.isRegister());
    EXPECT_TRUE(imm.kind() == Operand::Kind::Immediate && imm.isImmediate());
    EXPECT_TRUE(reg.getRegister() == x86::RBX && imm.getImmediate() == minimum);
}

struct InstructionCase {
    const char* name;
    std::variant<Instruction<X86_64>, Instruction<AArch64>, Instruction<RISCV64>,
                 Instruction<EmptyTestISA>> instruction;
    const OpcodeMetadata* metadata;
    std::vector<std::pair<Operand, Access>> operands;
};

class InstructionForms : public testing::TestWithParam<InstructionCase> {};

TEST_P(InstructionForms, BuildsExpectedInstruction) {
    const auto& test = GetParam();
    std::visit([&](const auto& instruction) {
        ASSERT_EQ(&instruction.metadata(), test.metadata);
        ASSERT_EQ(instruction.operands().size(), test.operands.size());
        ASSERT_EQ(instruction.metadata().operands().size(), test.operands.size());
        EXPECT_TRUE(instruction.metadata().accepts(instruction.operands()));

        for (std::size_t index = 0; index < test.operands.size(); ++index) {
            SCOPED_TRACE(index);
            const auto& [expected, access] = test.operands[index];
            const auto& operand = instruction.operands()[index];
            const auto& descriptor = instruction.metadata().operands()[index];

            ASSERT_EQ(operand.kind(), expected.kind());
            EXPECT_EQ(descriptor.kind(), expected.kind());
            EXPECT_EQ(descriptor.access(), access);
            if (expected.isRegister()) {
                EXPECT_EQ(operand.getRegister(), expected.getRegister());
            } else {
                EXPECT_EQ(operand.getImmediate(), expected.getImmediate());
                EXPECT_EQ(descriptor.registerClass(), nullptr);
            }
        }
    }, test.instruction);
}

const InstructionCase instructionCases[] = {
    {"X86Add", x86::add(x86::RAX, x86::RBX), &metadata<X86_64>(x86::Opcode::ADD64rr),
     {{Operand{x86::RAX}, Access::ReadWrite}, {Operand{x86::RBX}, Access::Read}}},
    {"AArch64Add", aarch64::add(aarch64::X1, aarch64::X2, aarch64::X3), &metadata<AArch64>(aarch64::Opcode::ADD64rr),
     {{Operand{aarch64::X1}, Access::Write}, {Operand{aarch64::X2}, Access::Read},
      {Operand{aarch64::X3}, Access::Read}}},
    {"RiscvAdd", riscv::add(riscv::X1, riscv::X2, riscv::X3), &metadata<RISCV64>(riscv::Opcode::ADD64rr),
     {{Operand{riscv::X1}, Access::Write}, {Operand{riscv::X2}, Access::Read},
      {Operand{riscv::X3}, Access::Read}}},
    {"X86Copy", x86::mov(x86::RAX, x86::RBX), &metadata<X86_64>(x86::Opcode::MOV64rr),
     {{Operand{x86::RAX}, Access::Write}, {Operand{x86::RBX}, Access::Read}}},
    {"AArch64Copy", aarch64::mov(aarch64::X1, aarch64::X2), &metadata<AArch64>(aarch64::Opcode::MOV64rr),
     {{Operand{aarch64::X1}, Access::Write}, {Operand{aarch64::X2}, Access::Read}}},
    {"RiscvCopy", riscv::mv(riscv::X1, riscv::X2), &metadata<RISCV64>(riscv::Opcode::MV64rr),
     {{Operand{riscv::X1}, Access::Write}, {Operand{riscv::X2}, Access::Read}}},
    {"X86Load", x86::mov(x86::RAX, -42), &metadata<X86_64>(x86::Opcode::MOV64ri),
     {{Operand{x86::RAX}, Access::Write}, {Operand{-42}, Access::None}}},
    {"AArch64Load", aarch64::mov(aarch64::X1, -42), &metadata<AArch64>(aarch64::Opcode::MOV64ri),
     {{Operand{aarch64::X1}, Access::Write}, {Operand{-42}, Access::None}}},
    {"RiscvLoad", riscv::li(riscv::X1, -42), &metadata<RISCV64>(riscv::Opcode::LI64ri),
     {{Operand{riscv::X1}, Access::Write}, {Operand{-42}, Access::None}}},
    {"NoOperands", Instruction<EmptyTestISA>{EmptyTestISA::Opcode::Empty, {}},
     &EmptyTestISA::metadata.front(), {}},
};

INSTANTIATE_TEST_SUITE_P(Forms, InstructionForms, testing::ValuesIn(instructionCases),
                         [](const testing::TestParamInfo<InstructionCase>& info) {
                             return info.param.name;
                         });

TEST(Lir, InstructionMetadata) {
    EXPECT_NE(x86::Opcode::MOV64ri, x86::Opcode::MOV64rr);
    EXPECT_EQ(metadata<X86_64>(x86::Opcode::MOV64ri).mnemonic(),
              metadata<X86_64>(x86::Opcode::MOV64rr).mnemonic());
}

TEST(Lir, RejectsInvalidOpcode) {
    EXPECT_THROW((void)Instruction<X86_64>(static_cast<x86::Opcode>(100), {}),
                 std::out_of_range);
}

struct InvalidOperandCase {
    const char* name;
    const OpcodeMetadata* metadata;
    std::vector<Operand> operands;
};

class InvalidInputs : public testing::TestWithParam<InvalidOperandCase> {};

TEST_P(InvalidInputs, RejectsOperands) {
    const auto& test = GetParam();
    EXPECT_FALSE(test.metadata->accepts(test.operands));
}

const InvalidOperandCase invalidOperandCases[] = {
    {"TooFew", &metadata<X86_64>(x86::Opcode::ADD64rr), {Operand{x86::RAX}}},
    {"TooMany", &metadata<X86_64>(x86::Opcode::ADD64rr), {Operand{x86::RAX}, Operand{x86::RBX}, Operand{x86::RCX}}},
    {"ExpectedRegister", &metadata<X86_64>(x86::Opcode::ADD64rr), {Operand{x86::RAX}, Operand{1}}},
    {"ExpectedImmediate", &metadata<X86_64>(x86::Opcode::MOV64ri), {Operand{x86::RAX}, Operand{x86::RBX}}},
    {"WrongRegisterClass", &restricted, {Operand{x86::RBX}}},
    {"ForeignRegister", &metadata<X86_64>(x86::Opcode::ADD64rr), {Operand{aarch64::X0}, Operand{x86::RBX}}},
    {"UnexpectedOperand", &EmptyTestISA::metadata.front(), {Operand{x86::RAX}}},
};

INSTANTIATE_TEST_SUITE_P(Operands, InvalidInputs, testing::ValuesIn(invalidOperandCases),
                         [](const testing::TestParamInfo<InvalidOperandCase>& info) {
                             return info.param.name;
                         });

TEST(Lir, ConstructorRejectsInvalidOperands) {
    EXPECT_THROW((void)Instruction<X86_64>(x86::Opcode::ADD64rr, {Operand{x86::RAX}}),
                 std::invalid_argument);
    EXPECT_THROW((void)Instruction<X86_64>(x86::Opcode::ADD64rr,
                                         {Operand{x86::RAX}, Operand{x86::RBX}, Operand{x86::RCX}}),
                 std::invalid_argument);
    EXPECT_THROW((void)x86::add(x86::RAX, aarch64::X0), std::invalid_argument);
    EXPECT_THROW((void)Instruction<X86_64>(x86::Opcode::MOV64ri,
                                         {Operand{x86::RAX}, Operand{x86::RBX}}),
                 std::invalid_argument);
}

TEST(Lir, RejectsInvalidRegisterAccess) {
    EXPECT_THROW((void)OperandDesc::reg(onlyRax, Access::None), std::invalid_argument);
}

TEST(Lir, RejectsForeignRegisterInClass) {
    const std::array mixed{x86::RAX, aarch64::X0};
    EXPECT_THROW((void)RegisterClass(x86::architecture, "Mixed", mixed),
                 std::invalid_argument);
}

TEST(Lir, RejectsForeignRegisterClassInInstruction) {
    EXPECT_THROW((void)OpcodeMetadata(aarch64::architecture, "foreign", restrictedOperands),
                 std::invalid_argument);
}

TEST(Lir, RejectsForeignImplicitRegister) {
    const std::array foreign{aarch64::X0};
    EXPECT_THROW((void)OpcodeMetadata(x86::architecture, "foreign", {}, foreign),
                 std::invalid_argument);
}

TEST(Lir, RejectsImmediateAccessorOnRegister) {
    EXPECT_THROW((void)Operand{x86::RAX}.getImmediate(), std::bad_variant_access);
}

TEST(Lir, RejectsRegisterAccessorOnImmediate) {
    EXPECT_THROW((void)Operand{42}.getRegister(), std::bad_variant_access);
}

TEST(Lir, ValueSemantics) {
    const Instruction<X86_64> original{x86::Opcode::MOV64ri, {Operand{x86::RAX}, Operand{-7}}};
    Instruction copy = original;
    EXPECT_TRUE(copy.opcode() == original.opcode());
    EXPECT_NE(copy.operands().data(), original.operands().data());

    Instruction moved = std::move(copy);
    EXPECT_TRUE(moved.opcode() == original.opcode());
    EXPECT_EQ(moved.operands()[1].getImmediate(), -7);

    copy = original;
    auto assigned = x86::mov(x86::RCX, x86::RBX);
    assigned = std::move(copy);
    EXPECT_TRUE(assigned.opcode() == original.opcode());
    EXPECT_EQ(assigned.operands()[0].getRegister(), x86::RAX);
    EXPECT_EQ(assigned.operands()[1].getImmediate(), -7);
}

} // namespace
