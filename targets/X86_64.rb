# frozen_string_literal: true

require_relative "../isa_dsl"

module ISA
  X86_64 = target :X86_64, namespace: :x86 do
    legacy = registers :RAX, :RBX, :RCX, :RDX, :RSI, :RDI, :RBP, bits: 64
    extended = register_family :R, 8..15, bits: 64
    register_class :GPR64 do
      members(*legacy, *extended)
    end

    instruction :ADD64rr do
      mnemonic "add"
      read_write :dst, :GPR64
      read       :src, :GPR64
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
