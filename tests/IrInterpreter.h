#pragma once
#include "TestSupport.h"
#include <functional>

// Small numeric reference executor, independent of emitted source and optimizer traversal.
inline std::map<std::string, Value> executeReference(const IrModule &module,
                                                     const std::map<std::string, Value> &parameters = {}) {
    enum class Signal { Normal, Break, Continue, Return };
    std::map<ValueId, Value> values;
    std::map<VariableId, Value> variables;
    std::map<std::string, Value> outputs;
    for (const auto &[id, v] : module.variables)
        variables[id] = v.initial;
    std::function<Signal(const IrBlock &)> run = [&](const IrBlock &block) {
        for (const auto &statement : block.statements) {
            if (statement.kind == StatementKind::Value) {
                const auto &instruction = module.at(statement.value);
                Value result;
                if (instruction.op == Op::Constant)
                    result = instruction.literal;
                else if (instruction.op == Op::Input || instruction.op == Op::Uniform)
                    result = parameters.at(instruction.symbol);
                else if (instruction.op == Op::GetVar)
                    result = variables.at(instruction.variable);
                else {
                    std::vector<Value> args;
                    for (auto id : instruction.args)
                        args.push_back(values.at(id));
                    auto computed =
                        evaluateOperation(instruction.op, instruction.type, args, instruction.symbol);
                    check(computed.has_value(), "Reference operation unsupported");
                    result = *computed;
                }
                values[instruction.id] = result;
                continue;
            }
            switch (statement.kind) {
            case StatementKind::SetVar:
                variables[statement.variable] = values.at(statement.value);
                break;
            case StatementKind::Output:
                outputs[statement.symbol] = values.at(statement.value);
                break;
            case StatementKind::If: {
                auto signal = run(statement.regions.at(values.at(statement.value).data[0] != 0 ? 0 : 1));
                if (signal != Signal::Normal)
                    return signal;
                break;
            }
            case StatementKind::Switch: {
                std::size_t selected = statement.labels.size();
                for (std::size_t i = 0; i < statement.labels.size(); ++i)
                    if (values.at(statement.value).data[0] == statement.labels[i]) {
                        selected = i;
                        break;
                    }
                auto signal = run(statement.regions.at(selected));
                if (signal != Signal::Normal && signal != Signal::Break)
                    return signal;
                break;
            }
            case StatementKind::ForLoop: {
                double end = values.at(statement.args[1]).data[0],
                       step = values.at(statement.args[2]).data[0];
                variables[statement.variable] = values.at(statement.args[0]);
                for (unsigned count = 0; count < statement.maxIterations; ++count) {
                    auto &index = variables.at(statement.variable).data[0];
                    if (!(step > 0 ? index < end : step < 0 && index > end))
                        break;
                    auto signal = run(statement.regions.at(0));
                    if (signal == Signal::Return)
                        return signal;
                    if (signal == Signal::Break)
                        break;
                    index += step;
                }
                break;
            }
            case StatementKind::WhileLoop:
                for (unsigned count = 0; count < statement.maxIterations; ++count) {
                    run(statement.regions.at(0));
                    if (outputs.at("cy_loop_condition").data[0] == 0)
                        break;
                    auto signal = run(statement.regions.at(1));
                    if (signal == Signal::Return)
                        return signal;
                    if (signal == Signal::Break)
                        break;
                }
                break;
            case StatementKind::Break:
                return Signal::Break;
            case StatementKind::Continue:
                return Signal::Continue;
            case StatementKind::Return:
                if (!statement.args.empty())
                    outputs[module.outputTypes.begin()->first] = values.at(statement.args[0]);
                return Signal::Return;
            default:
                throw std::runtime_error("Unsupported effect in numeric reference");
            }
        }
        return Signal::Normal;
    };
    run(module.body);
    outputs.erase("cy_loop_condition");
    return outputs;
}
