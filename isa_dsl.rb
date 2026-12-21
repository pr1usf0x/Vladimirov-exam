# frozen_string_literal: true

module ISA
  class DefinitionError < ArgumentError; end

  Target = Struct.new(:id, :namespace, :registers, :register_classes, :instructions, :immediate_prefix, keyword_init: true)
  Register = Struct.new(:id, :mnemonic, :bits, keyword_init: true)
  RegisterClass = Struct.new(:id, :members, keyword_init: true)
  Instruction = Struct.new(:id, :mnemonic, :operands, :implicit_defs, keyword_init: true)
  RegisterOperand = Struct.new(:name, :register_class, :access, keyword_init: true)
  ImmediateOperand = Struct.new(:name, keyword_init: true)

  def self.targets
    @targets ||= {}
  end

  def self.target(id, namespace: id.to_s.downcase.to_sym, &definition)
    raise DefinitionError, "duplicate target ID #{id.inspect}" if targets.key?(id)
    if targets.values.any? { |target| target.namespace == namespace }
      raise DefinitionError, "duplicate target namespace #{namespace.inspect}"
    end

    targets[id] = TargetBuilder.new(id, namespace).build(&definition)
  end

  class Builder
    private

    def identifier(id, role)
      return id if id.is_a?(Symbol) && /\A[A-Za-z_][A-Za-z0-9_]*\z/.match?(id.to_s)

      raise DefinitionError, "#{role} must be a symbolic identifier, got #{id.inspect}"
    end

    def mnemonic_text(value)
      return value.dup.freeze if value.is_a?(String) && /\A\S+\z/.match?(value)

      raise DefinitionError, "invalid mnemonic #{value.inspect}"
    end

    def insert(table, id, descriptor, role)
      raise DefinitionError, "duplicate #{role} #{id.inspect}" if table.key?(id)

      table[id] = descriptor.freeze
    end

    def identifiers(ids, role)
      ids.each { |id| identifier(id, role) }
      ids.uniq.freeze
    end
  end

  class TargetBuilder < Builder
    def initialize(id, namespace)
      @id = identifier(id, "target ID")
      @namespace = identifier(namespace, "target namespace")
      @registers = {}
      @register_classes = {}
      @instructions = {}
      @immediate_prefix = ""
    end

    def immediate_prefix(prefix)
      unless prefix.is_a?(String) && /\A[[:graph:]]*\z/.match?(prefix)
        raise DefinitionError, "invalid immediate prefix #{prefix.inspect}"
      end

      @immediate_prefix = prefix.dup.freeze
    end

    def register(id, bits:, mnemonic: nil)
      identifier(id, "register ID")
      unless bits.is_a?(Integer) && bits.between?(1, 0xffff_ffff)
        raise DefinitionError, "invalid width for register #{id.inspect}: #{bits.inspect}"
      end

      register = Register.new(id: id, mnemonic: mnemonic_text(mnemonic.nil? ? id.to_s.downcase : mnemonic), bits: bits)
      insert(@registers, id, register, "register ID")
      id
    end

    def registers(*ids, bits:)
      ids.map { |id| register(id, bits: bits) }
    end

    def register_family(prefix, indices, bits:)
      identifier(prefix, "register family prefix")
      registers(*indices.map { |index| :"#{prefix}#{index}" }, bits: bits)
    end

    def register_class(id, *members, &definition)
      identifier(id, "register class ID")
      if definition
        raise DefinitionError, "specify register class members once" unless members.empty?

        members = RegisterClassBuilder.new.build(&definition)
      end
      raise DefinitionError, "empty register class #{id.inspect}" if members.empty?

      register_class = RegisterClass.new(id: id, members: identifiers(members, "register reference"))
      insert(@register_classes, id, register_class, "register class ID")
    end

    def instruction(id, &definition)
      identifier(id, "instruction ID")
      descriptor = InstructionBuilder.new(id).build(&definition)
      insert(@instructions, id, descriptor, "instruction ID")
    end

    def build(&definition)
      raise DefinitionError, "missing definition block" unless definition

      instance_eval(&definition)
      @register_classes.each_value do |register_class|
        register_class.members.each { |id| check_reference(@registers, id, register_class.id, "register") }
      end
      signatures = {}
      @instructions.each_value do |instruction|
        signature = [instruction.mnemonic, instruction.operands.map(&:class)]
        if signatures.key?(signature)
          raise DefinitionError, "#{instruction.id} has the same factory signature as #{signatures[signature]}"
        end
        signatures[signature] = instruction.id

        instruction.implicit_defs.each do |id|
          check_reference(@registers, id, instruction.id, "implicit register")
        end
        instruction.operands.each do |operand|
          if operand.is_a?(RegisterOperand)
            check_reference(@register_classes, operand.register_class, instruction.id, "register class")
          end
        end
      end

      Target.new(id: @id, namespace: @namespace, registers: @registers.freeze, register_classes: @register_classes.freeze,
                 instructions: @instructions.freeze, immediate_prefix: @immediate_prefix).freeze
    rescue DefinitionError => error
      raise DefinitionError, "#{@id}: #{error.message}"
    end

    private

    def check_reference(table, id, owner, role)
      return if table.key?(id)

      raise DefinitionError, "#{owner} references unknown #{role} #{id.inspect}"
    end
  end

  class RegisterClassBuilder
    def members(*ids)
      @members.concat(ids)
    end

    def build(&definition)
      @members = []
      instance_eval(&definition)
      @members
    end
  end

  class InstructionBuilder < Builder
    def initialize(id)
      @id = id
      @operands = {}
      @implicit_defs = []
    end

    def mnemonic(value)
      raise DefinitionError, "mnemonic already specified" if @mnemonic

      @mnemonic = mnemonic_text(value)
    end

    def read(name, register_class)
      register_operand(name, register_class, :Read)
    end

    def write(name, register_class)
      register_operand(name, register_class, :Write)
    end

    def read_write(name, register_class)
      register_operand(name, register_class, :ReadWrite)
    end

    def immediate(name)
      identifier(name, "operand name")
      insert(@operands, name, ImmediateOperand.new(name: name), "operand name")
    end

    def implicit_write(*ids)
      @implicit_defs.concat(ids)
    end

    def build(&definition)
      raise DefinitionError, "missing definition block" unless definition

      instance_eval(&definition)
      raise DefinitionError, "missing mnemonic" unless @mnemonic

      Instruction.new(id: @id, mnemonic: @mnemonic, operands: @operands.values.freeze,
                      implicit_defs: identifiers(@implicit_defs, "implicit register reference"))
    rescue ArgumentError => error
      raise DefinitionError, "#{@id}: #{error.message}"
    end

    private

    def register_operand(name, register_class, access)
      identifier(name, "operand name")
      identifier(register_class, "register class reference")
      unless %i[Read Write ReadWrite].include?(access)
        raise DefinitionError, "invalid register access #{access.inspect}"
      end

      operand = RegisterOperand.new(name: name, register_class: register_class, access: access)
      insert(@operands, name, operand, "operand name")
    end
  end
end
