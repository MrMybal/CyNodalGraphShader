#pragma once
#include "Types.h"
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>

namespace CyNodalGraphShader {
struct Pin {
    PinId id = 0;
    std::string name;
    PinType type;
    bool output = false;
};
struct Link {
    std::uint64_t id = 0;
    PinId from = 0, to = 0;
    bool operator==(const Link &) const = default;
};
struct Group {
    std::uint64_t id = 0;
    std::string name;
    double x = 0, y = 0, width = 400, height = 240;
};
struct Reroute {
    std::uint64_t id = 0, link = 0;
    double x = 0, y = 0;
};
struct Variable {
    VariableId id = 0;
    std::string name;
    PinType type;
    Value initial;
};
struct CustomCodeNode {
    std::map<ShaderLanguage, std::string> variants; // function body; arguments are a0, a1, ...
    std::string dependency;                         // optional include/import directive supplied by the host
    bool pure = true;
};
struct Node {
    NodeId id = 0;
    Op op = Op::Constant;
    PinType type;
    std::string definition, category = "Math", symbol;
    Value literal;
    Frequency frequency = Frequency::Pixel;
    std::vector<NodeId> inputs;
    std::vector<PinType> inputTypes;
    std::vector<Pin> pins;
    NodeId next = 0;
    std::vector<NodeId> branches; // If: then/else; loop: body; Switch: cases followed by default
    std::vector<int> caseLabels;
    VariableId variable = 0;
    std::uint32_t maxIterations = 256;
    bool unroll = false;
    CustomCodeNode custom;
    double x = 0, y = 0;
};
class NodeGraph {
  public:
    std::string name = "Graph";
    ExecutionMode mode = ExecutionMode::Dataflow;
    NodeId entry = 0;
    std::map<NodeId, Node> nodes;
    std::vector<Link> links;
    std::vector<Group> groups;
    std::vector<Reroute> reroutes;
    std::map<VariableId, Variable> variables;
    std::map<std::string, NodeId> outputs;
    std::map<std::string, std::shared_ptr<NodeGraph>> subgraphs;
    NodeGraph() = default;
    NodeGraph(const NodeGraph &);
    NodeGraph &operator=(const NodeGraph &);
    NodeGraph(NodeGraph &&) noexcept = default;
    NodeGraph &operator=(NodeGraph &&) noexcept = default;
    std::uint64_t allocateId() {
        if (nextId_ == UINT64_MAX)
            throw std::overflow_error("Graph ID space exhausted");
        return nextId_++;
    }
    std::uint64_t nextId() const {
        return nextId_;
    }
    void restoreNextId(std::uint64_t id) {
        nextId_ = id;
    }
    NodeId add(Op, PinType = Float(), std::vector<NodeId> inputs = {});
    NodeId constant(Value, PinType = Float());
    NodeId input(std::string, PinType = Float(), Frequency = Frequency::Pixel);
    NodeId uniform(std::string, PinType = Float());
    VariableId addVariable(std::string, PinType = Float(), Value = {});
    Node &at(NodeId id) {
        return nodes.at(id);
    }
    const Node &at(NodeId id) const {
        return nodes.at(id);
    }
    using Compatibility = std::function<bool(PinType, PinType)>;
    bool connect(NodeId source, NodeId target, std::size_t inputIndex, std::string &error,
                 const Compatibility & = {});
    bool connectPins(PinId from, PinId to, std::string &error, const Compatibility & = {});
    void remove(NodeId);
    void disconnect(std::uint64_t link);

  private:
    std::uint64_t nextId_ = 1;
};
} // namespace CyNodalGraphShader
