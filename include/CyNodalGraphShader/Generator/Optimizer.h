#pragma once
#include "Ir.h"
#include <chrono>

namespace CyNodalGraphShader {
enum class OptimizationProfile { O0_Debug, O1_Fast, O2_Aggressive };
struct OptimizationOptions {
    OptimizationProfile profile = OptimizationProfile::O2_Aggressive;
    bool enablePreshaderHoisting = true, enableVertexHoisting = false;
    bool allowUnsafeAlgebra = false; // x*0 and reassociation require finite-math permission
    std::uint32_t maxInterpolators = 8;
};
struct OptimizationStats {
    std::size_t before = 0, after = 0, folded = 0, commoned = 0, textureDeduplicated = 0, dead = 0,
                prunedBranches = 0, preshaderOutputs = 0, vertexOutputs = 0, passes = 0;
    double milliseconds = 0;
};
struct PreshaderInstruction {
    ValueId id = 0;
    Op op = Op::Constant;
    PinType type;
    std::vector<ValueId> args;
    Value literal;
    std::string symbol;
};
struct PreshaderOutput {
    std::string name;
    ValueId value = 0;
    PinType type;
};
struct PreshaderProgram {
    std::vector<PreshaderInstruction> instructions;
    std::vector<PreshaderOutput> outputs;
    std::map<std::string, Value> evaluate(const std::map<std::string, Value> &parameters) const;
};
struct VertexHoist {
    std::string name;
    ValueId value = 0;
    PinType type;
};
struct OptimizationResult {
    OptimizationStats stats;
    PreshaderProgram preshader;
    std::vector<VertexHoist> vertexHoists;
};
OptimizationResult optimize(IrModule &, const OptimizationOptions &);
void analyzeFrequency(IrModule &);
PreshaderProgram extractPreshader(IrModule &);
} // namespace CyNodalGraphShader
