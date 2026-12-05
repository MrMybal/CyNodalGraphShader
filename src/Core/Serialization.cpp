#include "Json.h"
#include <CyNodalGraphShader/NodeRegistry.h>
#include <CyNodalGraphShader/Serialization.h>
#include <set>

namespace CyNodalGraphShader {
namespace {
using detail::Json;
Json idJson(std::uint64_t id) {
    return std::to_string(id);
}
std::uint64_t idRead(const Json &j) {
    const auto &s = j.string();
    std::uint64_t id = 0;
    auto r = std::from_chars(s.data(), s.data() + s.size(), id);
    if (r.ec != std::errc{} || r.ptr != s.data() + s.size())
        throw std::runtime_error("Invalid ID");
    return id;
}
template <class E> E enumeration(const Json &j, E last) {
    int n = j.integer();
    if (n < 0 || n > int(last))
        throw std::runtime_error("Unknown enum value");
    return static_cast<E>(n);
}
Json typeJson(PinType t) {
    return Json::Array{int(t.base), int(t.rows), int(t.cols), int(t.semantic), idJson(t.customTypeId)};
}
PinType typeRead(const Json &j) {
    const auto &a = j.array();
    if (a.size() != 5)
        throw std::runtime_error("Invalid type");
    auto r = a[1].integer(), c = a[2].integer();
    auto custom = idRead(a[4]);
    if (r < 1 || r > 4 || c < 1 || c > 4 || custom > UINT32_MAX)
        throw std::runtime_error("Invalid type shape");
    return {enumeration(a[0], BaseType::Custom), static_cast<std::uint8_t>(r), static_cast<std::uint8_t>(c),
            enumeration(a[3], SemanticTag::Custom), static_cast<std::uint32_t>(custom)};
}
Json valueJson(const Value &v) {
    Json::Array a;
    for (unsigned i = 0; i < v.size; ++i)
        a.emplace_back(v.data[i]);
    return a;
}
Value valueRead(const Json &j) {
    const auto &a = j.array();
    if (a.empty() || a.size() > 16)
        throw std::runtime_error("Invalid value shape");
    Value v;
    v.size = static_cast<std::uint8_t>(a.size());
    for (std::size_t i = 0; i < a.size(); ++i)
        v.data[i] = a[i].number();
    return v;
}
Json graphJson(const NodeGraph &g, unsigned depth) {
    if (depth > 32)
        throw std::runtime_error("Subgraph nesting limit");
    Json::Array nodes, variables, links, groups, reroutes;
    for (const auto &[id, n] : g.nodes) {
        Json::Array inputs, types, pins, branches, labels;
        Json::Object variants;
        for (auto v : n.inputs)
            inputs.push_back(idJson(v));
        for (auto t : n.inputTypes)
            types.push_back(typeJson(t));
        for (const auto &p : n.pins)
            pins.emplace_back(Json::Array{idJson(p.id), p.name, typeJson(p.type), p.output});
        for (auto b : n.branches)
            branches.push_back(idJson(b));
        for (auto l : n.caseLabels)
            labels.emplace_back(l);
        for (const auto &[lang, text] : n.custom.variants)
            variants[std::to_string(int(lang))] = text;
        nodes.emplace_back(Json::Object{{"id", idJson(id)},
                                        {"op", int(n.op)},
                                        {"type", typeJson(n.type)},
                                        {"definition", n.definition},
                                        {"category", n.category},
                                        {"symbol", n.symbol},
                                        {"literal", valueJson(n.literal)},
                                        {"frequency", int(n.frequency)},
                                        {"inputs", inputs},
                                        {"inputTypes", types},
                                        {"pins", pins},
                                        {"next", idJson(n.next)},
                                        {"branches", branches},
                                        {"labels", labels},
                                        {"variable", idJson(n.variable)},
                                        {"maxIterations", idJson(n.maxIterations)},
                                        {"unroll", n.unroll},
                                        {"custom", Json::Object{{"variants", variants},
                                                                {"dependency", n.custom.dependency},
                                                                {"pure", n.custom.pure}}},
                                        {"x", n.x},
                                        {"y", n.y}});
    }
    for (const auto &[id, v] : g.variables)
        variables.emplace_back(Json::Array{idJson(id), v.name, typeJson(v.type), valueJson(v.initial)});
    for (auto l : g.links)
        links.emplace_back(Json::Array{idJson(l.id), idJson(l.from), idJson(l.to)});
    for (const auto &v : g.groups)
        groups.emplace_back(Json::Array{idJson(v.id), v.name, v.x, v.y, v.width, v.height});
    for (auto v : g.reroutes)
        reroutes.emplace_back(Json::Array{idJson(v.id), idJson(v.link), v.x, v.y});
    Json::Object outputs, subs;
    for (const auto &[key, id] : g.outputs)
        outputs[key] = idJson(id);
    for (const auto &[key, sub] : g.subgraphs) {
        if (!sub)
            throw std::runtime_error("Null subgraph");
        subs[key] = graphJson(*sub, depth + 1);
    }
    return Json::Object{{"version", GraphSchemaVersion},
                        {"name", g.name},
                        {"mode", int(g.mode)},
                        {"entry", idJson(g.entry)},
                        {"nextId", idJson(g.nextId())},
                        {"nodes", nodes},
                        {"variables", variables},
                        {"links", links},
                        {"groups", groups},
                        {"reroutes", reroutes},
                        {"outputs", outputs},
                        {"subgraphs", subs}};
}
NodeGraph graphRead(const Json &j, unsigned depth) {
    if (depth > 32 || j.at("version").integer() != GraphSchemaVersion)
        throw std::runtime_error("Unsupported graph schema or nesting depth");
    NodeGraph g;
    g.name = j.at("name").string();
    g.mode = enumeration(j.at("mode"), ExecutionMode::Imperative);
    g.entry = idRead(j.at("entry"));
    std::set<std::uint64_t> ids;
    auto unique = [&](const Json &v) {
        auto id = idRead(v);
        if (!id || !ids.insert(id).second)
            throw std::runtime_error("Duplicate or zero ID");
        return id;
    };
    for (const auto &v : j.at("nodes").array()) {
        Node n;
        n.id = unique(v.at("id"));
        n.op = enumeration(v.at("op"), Op::Conversion);
        n.type = typeRead(v.at("type"));
        n.definition = v.at("definition").string();
        n.category = v.at("category").string();
        n.symbol = v.at("symbol").string();
        n.literal = valueRead(v.at("literal"));
        n.frequency = enumeration(v.at("frequency"), Frequency::Compute);
        for (const auto &a : v.at("inputs").array())
            n.inputs.push_back(idRead(a));
        for (const auto &a : v.at("inputTypes").array())
            n.inputTypes.push_back(typeRead(a));
        for (const auto &a : v.at("pins").array()) {
            const auto &p = a.array();
            n.pins.push_back({unique(p.at(0)), p.at(1).string(), typeRead(p.at(2)), p.at(3).boolean()});
        }
        if (n.inputs.size() != n.inputTypes.size() || n.pins.size() != n.inputs.size() + 1 ||
            !n.pins.front().output)
            throw std::runtime_error("Inconsistent node pins");
        n.next = idRead(v.at("next"));
        for (const auto &a : v.at("branches").array())
            n.branches.push_back(idRead(a));
        for (const auto &a : v.at("labels").array())
            n.caseLabels.push_back(a.integer());
        n.variable = idRead(v.at("variable"));
        auto limit = idRead(v.at("maxIterations"));
        if (limit > UINT32_MAX)
            throw std::runtime_error("Invalid iteration limit");
        n.maxIterations = static_cast<std::uint32_t>(limit);
        n.unroll = v.at("unroll").boolean();
        n.x = v.at("x").number();
        n.y = v.at("y").number();
        const auto &custom = v.at("custom");
        n.custom.pure = custom.at("pure").boolean();
        n.custom.dependency = custom.at("dependency").string();
        for (const auto &[lang, text] : custom.at("variants").object()) {
            int k = -1;
            auto r = std::from_chars(lang.data(), lang.data() + lang.size(), k);
            if (r.ec != std::errc{} || k < 0 || k > 2)
                throw std::runtime_error("Invalid custom language");
            n.custom.variants[static_cast<ShaderLanguage>(k)] = text.string();
        }
        g.nodes.emplace(n.id, std::move(n));
    }
    for (const auto &v : j.at("variables").array()) {
        const auto &a = v.array();
        auto id = unique(a.at(0));
        g.variables.emplace(id, Variable{id, a.at(1).string(), typeRead(a.at(2)), valueRead(a.at(3))});
    }
    for (const auto &v : j.at("links").array()) {
        const auto &a = v.array();
        g.links.push_back({unique(a.at(0)), idRead(a.at(1)), idRead(a.at(2))});
    }
    for (const auto &v : j.at("groups").array()) {
        const auto &a = v.array();
        g.groups.push_back({unique(a.at(0)), a.at(1).string(), a.at(2).number(), a.at(3).number(),
                            a.at(4).number(), a.at(5).number()});
    }
    for (const auto &v : j.at("reroutes").array()) {
        const auto &a = v.array();
        g.reroutes.push_back({unique(a.at(0)), idRead(a.at(1)), a.at(2).number(), a.at(3).number()});
    }
    for (const auto &[name, id] : j.at("outputs").object())
        g.outputs[name] = idRead(id);
    for (const auto &[name, sub] : j.at("subgraphs").object())
        g.subgraphs[name] = std::make_shared<NodeGraph>(graphRead(sub, depth + 1));
    auto next = idRead(j.at("nextId"));
    if (!next || (!ids.empty() && next <= *ids.rbegin()))
        throw std::runtime_error("Invalid ID allocator state");
    g.restoreNextId(next);
    auto exists = [&](NodeId id) {
        if (id && !g.nodes.contains(id))
            throw std::runtime_error("Dangling node reference");
    };
    exists(g.entry);
    for (const auto &[name, id] : g.outputs) {
        (void)name;
        exists(id);
    }
    for (const auto &[id, n] : g.nodes) {
        (void)id;
        for (auto a : n.inputs)
            exists(a);
        exists(n.next);
        for (auto b : n.branches)
            exists(b);
    }
    std::set<PinId> pinIds;
    for (const auto &[id, n] : g.nodes) {
        (void)id;
        for (const auto &p : n.pins)
            pinIds.insert(p.id);
    }
    std::set<PinId> outputPins, linkedInputs;
    for (const auto &[id, n] : g.nodes) {
        (void)id;
        for (std::size_t i = 1; i < n.pins.size(); ++i)
            if (n.pins[i].output)
                throw std::runtime_error("Inconsistent node pins");
        outputPins.insert(n.pins.front().id);
    }
    std::set<std::uint64_t> linkIds;
    for (const auto &link : g.links) {
        if (!pinIds.contains(link.from) || !pinIds.contains(link.to))
            throw std::runtime_error("Dangling link");
        // Links go from a result pin to an input pin, and an input accepts a single link.
        if (!outputPins.contains(link.from) || outputPins.contains(link.to) ||
            !linkedInputs.insert(link.to).second)
            throw std::runtime_error("Invalid link direction or duplicate input link");
        linkIds.insert(link.id);
    }
    // Earlier versions could leave reroutes behind a replaced link; they are purely visual: drop them.
    std::erase_if(g.reroutes, [&](const Reroute &r) { return !linkIds.contains(r.link); });
    return g;
}
} // namespace
std::string serialize(const NodeGraph &g) {
    return detail::dump(graphJson(g, 0));
}
bool deserialize(std::string_view text, NodeGraph &destination, std::string &error) {
    try {
        auto parsed = detail::JsonParser(text).parse();
        auto g = graphRead(parsed, 0);
        destination = std::move(g);
        error.clear();
        return true;
    } catch (const std::exception &e) {
        error = e.what();
        return false;
    }
}
void ShaderLibraryRegistry::loadDescriptor(std::string_view text) {
    auto j = detail::JsonParser(text).parse();
    // Validate the entire descriptor before committing it.
    ShaderLibraryRegistry copy = *this;
    for (const auto &item : j.at("functions").array()) {
        ShaderFunction f;
        f.id = item.at("id").string();
        f.name = item.at("name").string();
        f.result = typeRead(item.at("result"));
        for (const auto &t : item.at("parameters").array())
            f.parameters.push_back(typeRead(t));
        for (const auto &[key, value] : item.at("dependencies").object()) {
            ShaderLanguage lang = key == "slang"  ? ShaderLanguage::Slang
                                  : key == "glsl" ? ShaderLanguage::Glsl
                                                  : ShaderLanguage::Hlsl;
            if (key != "slang" && key != "glsl" && key != "hlsl")
                throw std::runtime_error("Unknown library language");
            f.dependencies[lang] = value.string();
        }
        copy.add(std::move(f));
    }
    *this = std::move(copy);
}
} // namespace CyNodalGraphShader
