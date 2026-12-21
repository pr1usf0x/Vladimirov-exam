#pragma once

#include "lir/lir.hpp"

#include <boost/intrusive/list.hpp>
#include <boost/pool/object_pool.hpp>

#include <memory>
#include <new>
#include <utility>

namespace lir {

// list_base_hook<> uses safe_link by default.
template <typename ISA>
class InstructionNode final : public boost::intrusive::list_base_hook<> {
public:
  explicit InstructionNode(Instruction<ISA> instruction) noexcept
      : instruction_(std::move(instruction)) {}

  InstructionNode(const InstructionNode &) = delete;
  InstructionNode &operator=(const InstructionNode &) = delete;

  const Instruction<ISA> &instruction() const noexcept { return instruction_; }

private:
  Instruction<ISA> instruction_;
};

// The arena owns its nodes and must outlive lists using them. All nodes must
// be unlinked before the arena is destroyed.
template <typename ISA>
class InstructionArena final {
public:
  InstructionArena() = default;
  InstructionArena(const InstructionArena &) = delete;
  InstructionArena &operator=(const InstructionArena &) = delete;

  // Copying an lvalue argument can throw before create() acquires a pool slot.
  // If the pool cannot allocate a slot, create() throws std::bad_alloc.
  InstructionNode<ISA> &create(Instruction<ISA> instruction) {
    auto *storage = pool_.malloc();
    if (!storage) {
      throw std::bad_alloc{};
    }

    // object_pool::construct takes lvalue references in Boost 1.92.
    // Construction moves the instruction and initializes the hook without
    // throwing, so an acquired slot always contains a fully constructed node.
    return *std::construct_at(storage, std::move(instruction));
  }

private:
  boost::object_pool<InstructionNode<ISA>> pool_;
};

// A node can be linked in only one list at a time. Erasure unlinks it and
// leaves its lifetime under the arena's control.
template <typename ISA>
using InstructionList = boost::intrusive::list<InstructionNode<ISA>>;

} // namespace lir
