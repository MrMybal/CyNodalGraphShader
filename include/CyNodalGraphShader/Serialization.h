#pragma once
#include "Graph.h"
#include <string_view>
namespace CyNodalGraphShader {
inline constexpr int GraphSchemaVersion = 1;
std::string serialize(const NodeGraph &);
// Transactional: malformed/unsupported input never changes destination.
bool deserialize(std::string_view, NodeGraph &destination, std::string &error);
} // namespace CyNodalGraphShader
