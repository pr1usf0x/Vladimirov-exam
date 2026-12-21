#include "lir/instruction_storage.hpp"
#include "lir/targets.hpp"

#include <gtest/gtest.h>

#include <array>
#include <type_traits>
#include <utility>

namespace lir {
namespace {

static_assert(!std::is_copy_constructible_v<InstructionNode<X86_64>>);
static_assert(!std::is_copy_assignable_v<InstructionNode<X86_64>>);
static_assert(!std::is_move_constructible_v<InstructionNode<X86_64>>);
static_assert(!std::is_move_assignable_v<InstructionNode<X86_64>>);
static_assert(!std::is_copy_constructible_v<InstructionArena<X86_64>>);
static_assert(!std::is_copy_assignable_v<InstructionArena<X86_64>>);
static_assert(!std::is_move_constructible_v<InstructionArena<X86_64>>);
static_assert(!std::is_move_assignable_v<InstructionArena<X86_64>>);
static_assert(!std::is_invocable_v<decltype(&InstructionArena<X86_64>::create),
                                   InstructionArena<X86_64>&, Instruction<AArch64>>);
static_assert(!std::is_invocable_v<decltype(&InstructionList<X86_64>::push_back),
                                   InstructionList<X86_64>&, InstructionNode<RISCV64>&>);

TEST(InstructionStorage, CreatesNodeByMovingInstruction) {
    InstructionArena<X86_64> arena;
    auto instruction = x86::mov(x86::RAX, 10);
    const auto* operands = instruction.operands().data();

    const auto& node = arena.create(std::move(instruction));
    EXPECT_FALSE(node.is_linked());
    EXPECT_EQ(node.instruction().opcode(), x86::Opcode::MOV64ri);
    ASSERT_EQ(node.instruction().operands().data(), operands);
    EXPECT_EQ(node.instruction().operands()[0].getRegister(), x86::RAX);
    EXPECT_EQ(node.instruction().operands()[1].getImmediate(), 10);
}

TEST(InstructionStorage, TraversesBothDirectionsAndReinsertsErasedNode) {
    InstructionArena<X86_64> arena;
    InstructionList<X86_64> instructions;
    auto& first = arena.create(x86::mov(x86::RAX, 10));
    auto& second = arena.create(x86::mov(x86::RBX, 20));
    auto& third = arena.create(x86::add(x86::RAX, x86::RBX));
    instructions.push_back(first);
    instructions.push_back(second);
    instructions.push_back(third);

    const std::array expected{&first, &second, &third};
    ASSERT_EQ(instructions.size(), expected.size());
    auto forward = instructions.cbegin();
    auto reverse = instructions.crbegin();
    for (std::size_t i = 0; i < expected.size(); ++i, ++forward, ++reverse) {
        EXPECT_EQ(&*forward, expected[i]);
        EXPECT_EQ(&*reverse, expected[expected.size() - 1 - i]);
    }

    EXPECT_EQ(instructions.erase(instructions.iterator_to(second)),
              instructions.iterator_to(third));
    EXPECT_FALSE(second.is_linked());
    EXPECT_EQ(second.instruction().operands()[1].getImmediate(), 20);
    instructions.push_front(second);
    EXPECT_EQ(&instructions.front(), &second);
}

TEST(InstructionStorage, KeepsNodeAddressesWhenPoolGrows) {
    InstructionArena<X86_64> arena;
    InstructionList<X86_64> instructions;
    auto& first = arena.create(x86::mov(x86::RAX, 10));
    auto* address = &first;
    instructions.push_back(first);
    for (int i = 0; i < 1024; ++i) {
        instructions.push_back(arena.create(x86::mov(x86::RBX, i)));
    }

    EXPECT_EQ(&instructions.front(), address);
    EXPECT_EQ(address->instruction().operands()[1].getImmediate(), 10);
    EXPECT_EQ(instructions.size(), 1025);
}

TEST(InstructionStorage, SplicesNodeBetweenLists) {
    InstructionArena<X86_64> arena;
    InstructionList<X86_64> source;
    InstructionList<X86_64> destination;
    auto& node = arena.create(x86::mov(x86::RAX, 10));
    auto& last = arena.create(x86::mov(x86::RBX, 20));
    source.push_back(node);
    destination.push_back(last);

    destination.splice(destination.begin(), source, source.begin());

    EXPECT_TRUE(source.empty());
    EXPECT_TRUE(node.is_linked());
    EXPECT_EQ(destination.size(), 2);
    EXPECT_EQ(&destination.front(), &node);
    EXPECT_EQ(&destination.back(), &last);
}

TEST(InstructionStorage, ListDestructionUnlinksNodesBeforeArenaDestruction) {
    InstructionArena<X86_64> arena;
    auto& node = arena.create(x86::mov(x86::RAX, 10));
    {
        InstructionList<X86_64> instructions;
        instructions.push_back(node);
    }

    EXPECT_FALSE(node.is_linked());
    EXPECT_EQ(node.instruction().operands()[1].getImmediate(), 10);
}

#ifndef NDEBUG
TEST(InstructionStorageDeathTest, ArenaDestructionChecksNodeIsUnlinked) {
    EXPECT_DEATH({
        InstructionList<X86_64> instructions;
        InstructionArena<X86_64> arena;
        instructions.push_back(arena.create(x86::mov(x86::RAX, 10)));
    }, "is_linked");
}
#endif

} // namespace
} // namespace lir
