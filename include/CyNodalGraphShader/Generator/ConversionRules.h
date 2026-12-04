#pragma once
#include "Ir.h"
#include <deque>

namespace CyNodalGraphShader {
struct ConversionStep {
    PinType destination;
    std::string operation;
};
class ITypeConversionRule {
  public:
    virtual ~ITypeConversionRule() = default;
    virtual std::vector<ConversionStep> candidates(PinType source, PinType destination) const = 0;
};
class TypeConversionRegistry {
  public:
    TypeConversionRegistry();
    void add(std::shared_ptr<ITypeConversionRule> rule) {
        rules_.push_back(std::move(rule));
    }
    std::optional<std::vector<ConversionStep>> find(PinType, PinType, unsigned maxHops = 2) const;

  private:
    std::vector<std::shared_ptr<ITypeConversionRule>> rules_;
};
} // namespace CyNodalGraphShader
