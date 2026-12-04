#include <CyNodalGraphShader/Contexts/BuiltinContexts.h>
namespace CyNodalGraphShader {
namespace {
class Context final : public IShaderContext {
    BuiltinContext kind;
    bool buffer;

  public:
    Context(BuiltinContext k, bool b) : kind(k), buffer(b) {}
    std::string name() const override {
        switch (kind) {
        case BuiltinContext::Material:
            return "Material";
        case BuiltinContext::PostProcess:
            return "PostProcess";
        case BuiltinContext::UI:
            return "UI";
        case BuiltinContext::Compute:
            return "Compute";
        case BuiltinContext::Vfx:
            return "Vfx";
        }
        return {};
    }
    ShaderStage stage() const override {
        return kind == BuiltinContext::Compute || kind == BuiltinContext::Vfx ? ShaderStage::Compute
                                                                              : ShaderStage::Fragment;
    }
    PreviewKind previewKind() const override {
        return kind == BuiltinContext::Material ? PreviewKind::Mesh3D
               : buffer                         ? PreviewKind::BufferTable
                                                : PreviewKind::Frame2D;
    }
    GraphConstraintProfile constraints() const override {
        GraphConstraintProfile p;
        p.requiredOutputs["OutColor"] = Float(4);
        p.availableInputs["UV"] = Float(2, SemanticTag::UV);
        if (kind == BuiltinContext::Material) {
            p.availableInputs["WorldPosLWC"] = {BaseType::Custom, 3, 1, SemanticTag::WorldPositionLWC,
                                                0x4c5743};
            p.availableInputs["WorldNormal"] = Float(3, SemanticTag::WorldNormal);
            p.availableInputs["VertexColor"] = Float(4);
            p.requiredOutputs.clear();
            p.requiredOutputs = {{"BaseColor", Float(3, SemanticTag::ColorLinear)},
                                 {"Roughness", Float()},
                                 {"Metallic", Float()},
                                 {"Normal", Float(3, SemanticTag::WorldNormal)},
                                 {"Emissive", Float(3, SemanticTag::ColorLinear)},
                                 {"Opacity", Float()}};
            p.requireLwcForWorldPosition = true;
        } else if (kind == BuiltinContext::PostProcess) {
            p.availableInputs["SceneColor"] = Float(4);
            p.availableInputs["SceneDepth"] = Float();
        } else if (kind == BuiltinContext::UI) {
            p.availableInputs["UiRectSize"] = Float(2);
            p.forbiddenNodeIds = {"SceneDepth", "WorldPosition"};
            p.maxTextureSamples = 16;
        } else {
            p.allowedExecutionModes = AllowedExecutionModes::Both;
            p.availableInputs.clear();
            p.availableInputs["DispatchId"] = {BaseType::UInt, 3, 1, SemanticTag::None, 0};
            p.forbiddenNodeIds = {"Discard"};
            p.maxLoopDepth = 8;
            p.maxLoopIterations = 4096;
            p.gradientPolicy = GradientPolicy::ExplicitLevelZero;
        }
        return p;
    }
};
} // namespace
std::shared_ptr<IShaderContext> makeContext(BuiltinContext k, bool b) {
    return std::make_shared<Context>(k, b);
}
void registerBuiltinContexts(ContextRegistry &r) {
    for (auto k : {BuiltinContext::Material, BuiltinContext::PostProcess, BuiltinContext::UI,
                   BuiltinContext::Compute, BuiltinContext::Vfx})
        r.add(makeContext(k));
}
} // namespace CyNodalGraphShader
