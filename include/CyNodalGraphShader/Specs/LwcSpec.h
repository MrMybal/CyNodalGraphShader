#pragma once
#include "../Generator/CodegenSpec.h"
#include "../Generator/ConversionRules.h"

namespace CyNodalGraphShader {
enum class LwcRepresentation { TileOffset, DoubleFloat, NativeFP64 };
struct LwcSpecConfig {
    LwcRepresentation representation = LwcRepresentation::DoubleFloat;
    double tileSize = 2097152.0;
};
inline PinType LwcVector3() {
    return {BaseType::Custom, 3, 1, SemanticTag::WorldPositionLWC, 0x4c5743};
}
struct DoubleFloat3 {
    std::array<float, 3> hi{}, lo{};
};
struct TileOffset3 {
    std::array<std::int64_t, 3> tile{};
    std::array<float, 3> offset{};
};
std::array<double, 3> subtractRelative(DoubleFloat3, DoubleFloat3);
std::array<double, 3> subtractRelative(TileOffset3, TileOffset3, double tileSize = 2097152.0);
class LwcConversionRule final : public ITypeConversionRule {
  public:
    std::vector<ConversionStep> candidates(PinType a, PinType b) const override;
};
class LwcSpec final : public ICodegenSpec {
  public:
    explicit LwcSpec(LwcSpecConfig config = {}) : config_(config) {}
    bool requiresFp64(const IrModule &) const override;
    std::string preamble(const IrModule &, ShaderLanguage) const override;
    std::string typeName(PinType, ShaderLanguage) const override;
    std::string zeroValue(PinType, ShaderLanguage) const override;
    std::string operation(const Instruction &, std::span<const std::string>, ShaderLanguage) const override;
    std::vector<std::shared_ptr<ISpecialLoweringPass>> passes(PassPhase) const override;

  private:
    LwcSpecConfig config_;
};
} // namespace CyNodalGraphShader
