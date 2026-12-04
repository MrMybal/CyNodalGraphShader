#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

namespace CyNodalGraphShader {
using NodeId = std::uint64_t;
using PinId = std::uint64_t;
using VariableId = std::uint64_t;
enum class BaseType {
    Bool,
    Int,
    UInt,
    Half,
    Float,
    Double,
    Texture2D,
    TextureCube,
    RWTexture2D,
    Sampler,
    Buffer,
    Struct,
    Exec,
    Custom
};
enum class SemanticTag {
    None,
    WorldPositionLWC,
    RelativeWorldPosition,
    LocalPosition,
    WorldNormal,
    TangentNormal,
    ColorSRGB,
    ColorLinear,
    ColorACEScg,
    UV,
    UnitCm,
    UnitMeters,
    AngleRad,
    AngleDeg,
    Custom
};
enum class ExecutionMode { Dataflow, Imperative };
enum class ShaderLanguage { Slang, Glsl, Hlsl };
enum class ShaderStage { Fragment, Vertex, Compute };
enum class PreviewKind { Mesh3D, Frame2D, BufferTable };
enum class Frequency { Const, Uniform, Vertex, Pixel, Compute };
struct PinType {
    BaseType base = BaseType::Float;
    std::uint8_t rows = 1, cols = 1;
    SemanticTag semantic = SemanticTag::None;
    std::uint32_t customTypeId = 0;
    bool operator==(const PinType &) const = default;
    bool numeric() const noexcept {
        return base <= BaseType::Double;
    }
    std::size_t lanes() const noexcept {
        return std::size_t(rows) * cols;
    }
    bool valid() const noexcept {
        return rows >= 1 && rows <= 4 && cols >= 1 && cols <= 4;
    }
};
inline PinType Float(std::uint8_t lanes = 1, SemanticTag semantic = SemanticTag::None) {
    return {BaseType::Float, lanes, 1, semantic, 0};
}
struct Value {
    std::array<double, 16> data{};
    std::uint8_t size = 1;
    Value() = default;
    explicit Value(double scalar) {
        data[0] = scalar;
    }
    Value(std::initializer_list<double> values) : size(static_cast<std::uint8_t>(values.size())) {
        if (values.size() > data.size() || values.size() == 0)
            throw std::invalid_argument("Value requires 1..16 components");
        std::copy(values.begin(), values.end(), data.begin());
    }
    double at(std::size_t i) const {
        return data[size == 1 ? 0 : i];
    }
    bool operator==(const Value &) const = default;
};
enum class Severity { Info, Warning, Error };
struct Diagnostic {
    Severity severity = Severity::Error;
    std::string code, message;
    NodeId node = 0;
    int line = 0;
};
enum class Op {
    Constant,
    Input,
    Uniform,
    Add,
    Subtract,
    Multiply,
    Divide,
    Negate,
    Sin,
    Cos,
    Tan,
    Abs,
    Floor,
    Ceil,
    Fract,
    Sqrt,
    Rsqrt,
    Exp,
    Log,
    Pow,
    Min,
    Max,
    Clamp,
    Saturate,
    Lerp,
    Dot,
    Cross,
    Length,
    Normalize,
    Less,
    Greater,
    Equal,
    And,
    Or,
    Not,
    BitAnd,
    BitOr,
    BitXor,
    ShiftLeft,
    Select,
    Swizzle,
    Cast,
    Construct,
    MatrixMultiply,
    Fma,
    Sample,
    SampleLevel,
    SampleGrad,
    Ddx,
    Ddy,
    CustomCode,
    LibraryCall,
    Subgraph,
    GetVar,
    DeclareVar,
    SetVar,
    Sequence,
    If,
    Switch,
    ForLoop,
    WhileLoop,
    Break,
    Continue,
    Return,
    Discard,
    Barrier,
    ImageStore,
    AtomicAdd,
    Output,
    LwcSubtract,
    LwcAddOffset,
    LwcToRelative,
    Conversion
};
bool isPure(Op) noexcept;
std::string opName(Op);
bool hasErrors(const std::vector<Diagnostic> &);
bool validIdentifier(const std::string &);
} // namespace CyNodalGraphShader
