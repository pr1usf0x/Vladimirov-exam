#include "lir/assembly_printer.hpp"
#include "lir/targets.hpp"

#include <gtest/gtest.h>

#include <limits>
#include <sstream>

namespace lir {
namespace {

TEST(AssemblyPrinter, X86IntelSyntax) {
    std::ostringstream out;
    writeAssembly(out, x86::mov(x86::RAX, 10)) << '\n';
    writeAssembly(out, x86::mov(x86::RBX, 20)) << '\n';
    writeAssembly(out, x86::add(x86::RAX, x86::RBX)) << '\n';
    writeAssembly(out, x86::mov(x86::RCX, x86::RAX));
    EXPECT_EQ(out.str(), "mov rax, 10\nmov rbx, 20\nadd rax, rbx\nmov rcx, rax");
}

TEST(AssemblyPrinter, AArch64Syntax) {
    std::ostringstream out;
    writeAssembly(out, aarch64::mov(aarch64::X1, 10)) << '\n';
    writeAssembly(out, aarch64::mov(aarch64::X2, 20)) << '\n';
    writeAssembly(out, aarch64::add(aarch64::X3, aarch64::X1, aarch64::X2)) << '\n';
    writeAssembly(out, aarch64::mov(aarch64::X4, aarch64::X3));
    EXPECT_EQ(out.str(), "mov x1, #10\nmov x2, #20\nadd x3, x1, x2\nmov x4, x3");
}

TEST(AssemblyPrinter, RiscvSyntax) {
    std::ostringstream out;
    writeAssembly(out, riscv::li(riscv::X1, 10)) << '\n';
    writeAssembly(out, riscv::li(riscv::X2, 20)) << '\n';
    writeAssembly(out, riscv::add(riscv::X3, riscv::X1, riscv::X2)) << '\n';
    writeAssembly(out, riscv::mv(riscv::X4, riscv::X3));
    EXPECT_EQ(out.str(), "li x1, 10\nli x2, 20\nadd x3, x1, x2\nmv x4, x3");
}

TEST(AssemblyPrinter, PrintsFullSignedImmediateInDecimal) {
    std::ostringstream out;
    out << std::hex;
    writeAssembly(out, aarch64::mov(aarch64::X1, std::numeric_limits<Operand::Immediate>::min()));
    EXPECT_EQ(out.str(), "mov x1, #-9223372036854775808");
}

} // namespace
} // namespace lir
