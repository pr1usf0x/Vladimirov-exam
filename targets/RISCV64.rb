# frozen_string_literal: true

require_relative "../isa_dsl"

module ISA
  RISCV64 = target :RISCV64 do
    gprs = register_family :X, 5..31, bits: 64
    gprs += register_family :X, 1..4, bits: 64
    register_class :GPR64, *gprs

    instruction :ADD64rr do
      mnemonic "add"
      write :dst, :GPR64
      read  :lhs, :GPR64
      read  :rhs, :GPR64
    end

    instruction :MV64rr do
      mnemonic "mv"
      write :dst, :GPR64
      read  :src, :GPR64
    end

    instruction :LI64ri do
      mnemonic "li"
      write     :dst, :GPR64
      immediate :imm
    end
  end
end
