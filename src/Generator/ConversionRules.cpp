#include <CyNodalGraphShader/Generator/ConversionRules.h>

namespace CyNodalGraphShader {
namespace {
class NumericConversions final : public ITypeConversionRule {
  public:
    std::vector<ConversionStep> candidates(PinType a, PinType b) const override {
        if (!a.numeric() || !b.numeric() ||
            (a.semantic != b.semantic &&
             (b.semantic != SemanticTag::None || a.semantic == SemanticTag::WorldPositionLWC)) ||
            a.customTypeId != b.customTypeId)
            return {};
        if (a.cols != b.cols || (a.cols != 1 && a.rows != b.rows))
            return {};
        if (a.rows < b.rows && a.rows != 1)
            return {};
        return {{b, "cast"}};
    }
};
class SemanticConversions final : public ITypeConversionRule {
  public:
    std::vector<ConversionStep> candidates(PinType a, PinType b) const override {
        if (a.base != b.base || a.rows != b.rows || a.cols != b.cols || !a.numeric())
            return {};
        if (a.semantic == SemanticTag::UnitCm && b.semantic == SemanticTag::UnitMeters)
            return {{b, "cm_to_m"}};
        if (a.semantic == SemanticTag::UnitMeters && b.semantic == SemanticTag::UnitCm)
            return {{b, "m_to_cm"}};
        if (a.semantic == SemanticTag::AngleDeg && b.semantic == SemanticTag::AngleRad)
            return {{b, "deg_to_rad"}};
        if (a.semantic == SemanticTag::AngleRad && b.semantic == SemanticTag::AngleDeg)
            return {{b, "rad_to_deg"}};
        if (a.rows == 3 && a.semantic == SemanticTag::ColorSRGB &&
            (b.semantic == SemanticTag::ColorLinear || b.semantic == SemanticTag::ColorACEScg)) {
            auto t = b;
            t.semantic = SemanticTag::ColorLinear;
            return {{t, "srgb_to_linear"}};
        }
        if (a.rows == 3 && a.semantic == SemanticTag::ColorLinear && b.semantic == SemanticTag::ColorSRGB)
            return {{b, "linear_to_srgb"}};
        if (a.rows == 3 && a.semantic == SemanticTag::ColorLinear && b.semantic == SemanticTag::ColorACEScg)
            return {{b, "linear_to_aces"}};
        if (a.rows == 3 && a.semantic == SemanticTag::ColorACEScg &&
            (b.semantic == SemanticTag::ColorLinear || b.semantic == SemanticTag::ColorSRGB)) {
            auto t = b;
            t.semantic = SemanticTag::ColorLinear;
            return {{t, "aces_to_linear"}};
        }
        return {};
    }
};
} // namespace
TypeConversionRegistry::TypeConversionRegistry() {
    add(std::make_shared<NumericConversions>());
    add(std::make_shared<SemanticConversions>());
}
std::optional<std::vector<ConversionStep>> TypeConversionRegistry::find(PinType a, PinType b,
                                                                        unsigned hops) const {
    if (a == b)
        return std::vector<ConversionStep>{};
    struct State {
        PinType type;
        std::vector<ConversionStep> steps;
    };
    std::deque<State> queue{{a, {}}};
    std::vector<PinType> seen{a};
    while (!queue.empty()) {
        auto state = std::move(queue.front());
        queue.pop_front();
        if (state.steps.size() >= hops)
            continue;
        for (const auto &rule : rules_)
            for (auto step : rule->candidates(state.type, b)) {
                auto path = state.steps;
                path.push_back(step);
                if (step.destination == b)
                    return path;
                if (std::find(seen.begin(), seen.end(), step.destination) == seen.end()) {
                    seen.push_back(step.destination);
                    queue.push_back({step.destination, std::move(path)});
                }
            }
    }
    return std::nullopt;
}
} // namespace CyNodalGraphShader
