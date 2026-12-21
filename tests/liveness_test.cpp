#include "lir/instruction_storage.hpp"
#include "lir/liveness_analysis.hpp"
#include "lir/targets.hpp"

#include <gtest/gtest.h>

#include <array>

namespace lir {
namespace {

static_assert(std::bidirectional_iterator<InstructionList<X86_64>::iterator>);
static_assert(std::bidirectional_iterator<InstructionList<X86_64>::const_iterator>);

TEST(RegisterUsage, ExplicitOperands) {
    const auto armAdd = aarch64::add(aarch64::X0, aarch64::X1, aarch64::X1);
    EXPECT_EQ(armAdd.uses(), (std::set<Register, RegisterLess>{aarch64::X1}));
    EXPECT_EQ(armAdd.defs(), (std::set<Register, RegisterLess>{aarch64::X0}));

    const auto x86Add = x86::add(x86::RAX, x86::RBX);
    EXPECT_EQ(x86Add.uses(), (std::set<Register, RegisterLess>{x86::RAX, x86::RBX}));
    EXPECT_EQ(x86Add.defs(), (std::set<Register, RegisterLess>{x86::RAX}));

    const auto copy = riscv::mv(riscv::X1, riscv::X2);
    EXPECT_EQ(copy.uses(), (std::set<Register, RegisterLess>{riscv::X2}));
    EXPECT_EQ(copy.defs(), (std::set<Register, RegisterLess>{riscv::X1}));

    const auto load = riscv::li(riscv::X1, 42);
    EXPECT_TRUE(load.uses().empty());
    EXPECT_EQ(load.defs(), (std::set<Register, RegisterLess>{riscv::X1}));
}

constexpr std::array implicitOperands{
    OperandDesc::reg(x86::GPR64, OperandDesc::Access::Read),
};
constexpr std::array implicitDefs{x86::RBX, x86::RDX};

struct ImplicitTestISA {
    static constexpr auto id = X86_64::id;
    enum class Opcode { Implicit };
    static constexpr std::array metadata{
        OpcodeMetadata{id, "implicit", implicitOperands, implicitDefs},
    };
};

TEST(Liveness, ImplicitDefinitionsCombineWithExplicitReads) {
    const std::array instructions{
        Instruction<ImplicitTestISA>{ImplicitTestISA::Opcode::Implicit, {Operand{x86::RAX}}},
    };
    const std::set<Register, RegisterLess> liveExit{x86::RBX, x86::RCX, x86::RDX};

    EXPECT_EQ(instructions.front().uses(), (std::set<Register, RegisterLess>{x86::RAX}));
    EXPECT_EQ(instructions.front().defs(), (std::set<Register, RegisterLess>{x86::RBX, x86::RDX}));

    const auto result = LivenessAnalysis{}.run(instructions.begin(), instructions.end(), liveExit);
    ASSERT_EQ(result.size(), 1);
    EXPECT_EQ(result[0].liveIn, (std::set<Register, RegisterLess>{x86::RAX, x86::RCX}));
    EXPECT_EQ(result[0].liveOut, liveExit);
}

TEST(Liveness, ReturnsIntrusiveListResultsInInstructionOrder) {
    InstructionArena<X86_64> arena;
    InstructionList<X86_64> instructions;
    instructions.push_back(arena.create(x86::mov(x86::RAX, 10)));
    instructions.push_back(arena.create(x86::add(x86::RAX, x86::RBX)));
    instructions.push_back(arena.create(x86::mov(x86::RCX, x86::RAX)));
    const std::set<Register, RegisterLess> liveExit{x86::RCX, x86::RDX};

    const auto result = LivenessAnalysis{}.run(instructions.cbegin(), instructions.cend(), liveExit);
    ASSERT_EQ(result.size(), 3);
    EXPECT_EQ(result[0].liveIn, (std::set<Register, RegisterLess>{x86::RBX, x86::RDX}));
    EXPECT_EQ(result[0].liveOut, (std::set<Register, RegisterLess>{x86::RAX, x86::RBX, x86::RDX}));
    EXPECT_EQ(result[1].liveIn, (std::set<Register, RegisterLess>{x86::RAX, x86::RBX, x86::RDX}));
    EXPECT_EQ(result[1].liveOut, (std::set<Register, RegisterLess>{x86::RAX, x86::RDX}));
    EXPECT_EQ(result[2].liveIn, (std::set<Register, RegisterLess>{x86::RAX, x86::RDX}));
    EXPECT_EQ(result[2].liveOut, liveExit);
}

TEST(Liveness, AArch64ThreeOperandAddWithEmptyExit) {
    const std::array instructions{
        aarch64::add(aarch64::X0, aarch64::X1, aarch64::X2),
    };
    const auto result = LivenessAnalysis{}.run(instructions.begin(), instructions.end(), {});
    ASSERT_EQ(result.size(), 1);
    EXPECT_EQ(result[0].liveIn, (std::set<Register, RegisterLess>{aarch64::X1, aarch64::X2}));
    EXPECT_TRUE(result[0].liveOut.empty());
}

TEST(Liveness, RiscvDefinitionOnlyKillsRegisterFromSameArchitecture) {
    ASSERT_EQ(riscv::X5.id(), aarch64::X0.id());
    const std::array instructions{
        riscv::li(riscv::X5, 42),
        riscv::add(riscv::X5, riscv::X5, riscv::X6),
    };
    const std::set<Register, RegisterLess> liveExit{riscv::X5, aarch64::X0};
    ASSERT_EQ(liveExit.size(), 2);

    const auto result = LivenessAnalysis{}.run(instructions.begin(), instructions.end(), liveExit);
    ASSERT_EQ(result.size(), 2);
    EXPECT_EQ(result[0].liveIn, (std::set<Register, RegisterLess>{riscv::X6, aarch64::X0}));
    EXPECT_EQ(result[0].liveOut, (std::set<Register, RegisterLess>{riscv::X5, riscv::X6, aarch64::X0}));
    EXPECT_EQ(result[1].liveIn, (std::set<Register, RegisterLess>{riscv::X5, riscv::X6, aarch64::X0}));
    EXPECT_EQ(result[1].liveOut, liveExit);
}

TEST(Liveness, EmptyRangeReturnsNoInstructionResults) {
    const InstructionList<X86_64> instructions;
    EXPECT_TRUE(LivenessAnalysis{}.run(instructions.cbegin(), instructions.cend(), {x86::RAX}).empty());
}

TEST(Liveness, OverwriteKillsOldValueBeforeItsFirstRead) {
    const std::array instructions{
        x86::mov(x86::RAX, 10),
        x86::mov(x86::RAX, 20),
        x86::mov(x86::RBX, x86::RAX),
    };
    const auto result = LivenessAnalysis{}.run(instructions.begin(), instructions.end(), {x86::RBX});
    ASSERT_EQ(result.size(), 3);
    EXPECT_TRUE(result[0].liveIn.empty());
    EXPECT_TRUE(result[0].liveOut.empty());
    EXPECT_TRUE(result[1].liveIn.empty());
    EXPECT_EQ(result[1].liveOut, (std::set<Register, RegisterLess>{x86::RAX}));
    EXPECT_EQ(result[2].liveIn, (std::set<Register, RegisterLess>{x86::RAX}));
    EXPECT_EQ(result[2].liveOut, (std::set<Register, RegisterLess>{x86::RBX}));
}

} // namespace
} // namespace lir
