#pragma once
#include "Graph.h"
#include <set>

namespace CyNodalGraphShader {
enum class AllowedExecutionModes { DataflowOnly, ImperativeOnly, Both };
enum class GradientPolicy { Reject, ExplicitLevelZero };
struct GraphConstraintProfile {
    AllowedExecutionModes allowedExecutionModes = AllowedExecutionModes::Both;
    std::set<ShaderLanguage> allowedTargetLanguages{ShaderLanguage::Slang, ShaderLanguage::Glsl,
                                                    ShaderLanguage::Hlsl};
    std::set<std::string> allowedNodeCategories, forbiddenNodeIds;
    bool allowCustomCodeNodes = true, allowFp64 = false, requireLwcForWorldPosition = false;
    std::set<ShaderLanguage> allowedCustomCodeLanguages{ShaderLanguage::Slang, ShaderLanguage::Glsl,
                                                        ShaderLanguage::Hlsl};
    std::uint32_t maxTextureSamples = 64, maxInterpolators = 8, maxLoopDepth = 4, maxLoopIterations = 1024;
    bool requireStaticLoopBounds = false;
    GradientPolicy gradientPolicy = GradientPolicy::Reject;
    std::map<std::string, PinType> availableInputs, requiredOutputs;
};
class IShaderContext {
  public:
    virtual ~IShaderContext() = default;
    virtual std::string name() const = 0;
    virtual GraphConstraintProfile constraints() const = 0;
    virtual ShaderStage stage() const = 0;
    virtual PreviewKind previewKind() const = 0;
};
class ContextRegistry {
  public:
    void add(std::shared_ptr<IShaderContext> context) {
        contexts_[context->name()] = std::move(context);
    }
    std::shared_ptr<const IShaderContext> find(const std::string &name) const {
        auto it = contexts_.find(name);
        return it == contexts_.end() ? nullptr : it->second;
    }

  private:
    std::map<std::string, std::shared_ptr<IShaderContext>> contexts_;
};
std::vector<Diagnostic> validateGraph(const NodeGraph &, const GraphConstraintProfile &, ShaderLanguage,
                                      ShaderStage = ShaderStage::Fragment);
} // namespace CyNodalGraphShader
