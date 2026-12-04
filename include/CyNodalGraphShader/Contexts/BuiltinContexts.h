#pragma once
#include "../Context.h"
namespace CyNodalGraphShader {
enum class BuiltinContext { Material, PostProcess, UI, Compute, Vfx };
std::shared_ptr<IShaderContext> makeContext(BuiltinContext, bool bufferPreview = false);
void registerBuiltinContexts(ContextRegistry &);
} // namespace CyNodalGraphShader
