#pragma once
#include "../NodeRegistry.h"
#include <span>

namespace CyNodalGraphShader {
using ValueId = std::uint32_t;
struct Instruction {
    ValueId id = 0;
    Op op = Op::Constant;
    PinType type;
    std::vector<ValueId> args;
    Value literal;
    std::string symbol;
    Frequency frequency = Frequency::Const;
    NodeId source = 0;
    VariableId variable = 0;
    CustomCodeNode custom;
    bool pure = true, live = true, divergent = false;
};
struct IrBlock;
enum class StatementKind {
    Value,
    SetVar,
    If,
    Switch,
    ForLoop,
    WhileLoop,
    Break,
    Continue,
    Return,
    Discard,
    Barrier,
    ImageStore,
    AtomicAdd,
    Output
};
struct IrStatement {
    StatementKind kind = StatementKind::Value;
    ValueId value = 0;
    std::vector<ValueId> args;
    VariableId variable = 0;
    std::string symbol;
    std::vector<IrBlock> regions;
    std::vector<int> labels;
    std::uint32_t maxIterations = 256;
    bool unroll = false, divergent = false;
    NodeId source = 0;
};
struct IrBlock {
    std::vector<IrStatement> statements;
};
using IrIfRegion = IrStatement;
using IrLoopRegion = IrStatement;
using IrSwitchRegion = IrStatement;
struct IrModule {
    std::vector<Instruction> instructions;
    IrBlock body;
    std::map<VariableId, Variable> variables;
    std::map<std::string, PinType> outputTypes;
    std::map<std::string, ValueId> outputs;
    ExecutionMode mode = ExecutionMode::Dataflow;
    ValueId add(Instruction i) {
        i.id = static_cast<ValueId>(instructions.size() + 1);
        instructions.push_back(std::move(i));
        return instructions.back().id;
    }
    Instruction &at(ValueId id) {
        return instructions.at(id - 1);
    }
    const Instruction &at(ValueId id) const {
        return instructions.at(id - 1);
    }
    std::size_t liveInstructionCount() const;
};
// CPU semantics shared by folding and preshader. Unsupported/undefined operations return nullopt.
std::optional<Value> evaluateOperation(Op, PinType, std::span<const Value>, std::string_view symbol = {});
std::vector<Diagnostic> verifyIr(const IrModule &);
} // namespace CyNodalGraphShader
