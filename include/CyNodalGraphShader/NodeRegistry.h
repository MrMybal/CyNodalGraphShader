#pragma once
#include "Context.h"

namespace CyNodalGraphShader {
struct NodeDef {
    std::string id, label, category;
    Op op = Op::Constant;
    PinType output;
    std::vector<PinType> inputs;
};
class NodeRegistry {
  public:
    void add(NodeDef def) {
        if (!defs_.emplace(def.id, std::move(def)).second)
            throw std::invalid_argument("Duplicate node definition");
    }
    const NodeDef *find(const std::string &id) const {
        auto it = defs_.find(id);
        return it == defs_.end() ? nullptr : &it->second;
    }
    std::vector<NodeDef> palette(const GraphConstraintProfile &) const;
    NodeId instantiate(NodeGraph &, const std::string &) const;

  private:
    std::map<std::string, NodeDef> defs_;
};
struct ShaderFunction {
    std::string id, name, category = "Library";
    PinType result;
    std::vector<PinType> parameters;
    std::map<ShaderLanguage, std::string> dependencies;
    std::map<ShaderLanguage, std::string> bodies; // optional inline function bodies
};
class ShaderLibraryRegistry {
  public:
    void add(ShaderFunction);
    const ShaderFunction *find(const std::string &) const;
    void expose(NodeRegistry &) const;
    void loadDescriptor(std::string_view json);

  private:
    std::map<std::string, ShaderFunction> functions_;
};
void registerStandardLibrary(NodeRegistry &);
} // namespace CyNodalGraphShader
