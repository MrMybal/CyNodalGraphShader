#pragma once
#include "Backend.h"
#include "ConversionRules.h"

namespace CyNodalGraphShader {
struct GenerationOptions {
    ShaderLanguage language = ShaderLanguage::Slang;
    BackendOptions backend;
    OptimizationOptions optimization;
    GraphConstraintProfile constraints;
    std::shared_ptr<const IShaderContext> context;
    std::vector<std::shared_ptr<ICodegenSpec>> specs;
};
struct GeneratedShader {
    bool success = false;
    std::string source, vertexSource;
    IrModule ir;
    OptimizationStats stats;
    PreshaderProgram preshader;
    std::vector<VertexHoist> vertexHoists;
    std::vector<ResourceBinding> bindings;
    std::map<std::string, PinType> uniformTypes;
    std::vector<Diagnostic> diagnostics;
};
IrModule lowerGraph(const NodeGraph &, const TypeConversionRegistry &, std::vector<Diagnostic> &);
class ShaderGraphGenerator {
  public:
    BackendRegistry backends;
    TypeConversionRegistry conversions;
    ShaderLibraryRegistry libraries;
    std::shared_ptr<ICodeConverter> converter;
    GeneratedShader generate(const NodeGraph &, GenerationOptions = {}) const;
};
using CyNodalGraphShaderGenerator = ShaderGraphGenerator;
} // namespace CyNodalGraphShader
