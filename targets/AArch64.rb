# frozen_string_literal: true

require_relative "../isa_dsl"

module ISA
  AArch64 = target :AArch64 do
    immediate_prefix "#"

    gprs = register_family :X, 0..30, bits: 64
    register_class :GPR64, *gprs

    instruction :ADD64rr do
      mnemonic "add"
      write :dst, :GPR64
      read  :lhs, :GPR64
      read  :rhs, :GPR64
    end

    instruction :MOV64rr do
      mnemonic "mov"
      write :dst, :GPR64
      read  :src, :GPR64
    end

    instruction :MOV64ri do
      mnemonic "mov"
      write     :dst, :GPR64
      immediate :imm
    end
  end
end
