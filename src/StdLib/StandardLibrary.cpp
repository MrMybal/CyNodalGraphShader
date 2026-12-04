#include <CyNodalGraphShader/NodeRegistry.h>
namespace CyNodalGraphShader {
void registerStandardLibrary(NodeRegistry &r) {
    for (auto op : {Op::Add, Op::Subtract, Op::Multiply, Op::Divide, Op::Pow, Op::Min, Op::Max})
        r.add({opName(op), opName(op), "Math", op, Float(), {Float(), Float()}});
    PinType boolean{BaseType::Bool, 1, 1, SemanticTag::None, 0},
        integer{BaseType::Int, 1, 1, SemanticTag::None, 0};
    for (auto op : {Op::Less, Op::Greater, Op::Equal})
        r.add({opName(op), opName(op), "Logic", op, boolean, {Float(), Float()}});
    for (auto op : {Op::And, Op::Or})
        r.add({opName(op), opName(op), "Logic", op, boolean, {boolean, boolean}});
    r.add({"Not", "Not", "Logic", Op::Not, boolean, {boolean}});
    for (auto op : {Op::BitAnd, Op::BitOr, Op::BitXor, Op::ShiftLeft})
        r.add({opName(op), opName(op), "Bitwise", op, integer, {integer, integer}});
    for (auto op : {Op::Sin, Op::Cos, Op::Tan, Op::Abs, Op::Floor, Op::Ceil, Op::Fract, Op::Sqrt, Op::Rsqrt,
                    Op::Exp, Op::Log, Op::Negate, Op::Saturate, Op::Cast})
        r.add({opName(op), opName(op), "Math", op, Float(), {Float()}});
    for (auto op : {Op::Lerp, Op::Clamp, Op::Fma})
        r.add({opName(op), opName(op), "Math", op, Float(), {Float(), Float(), Float()}});
    r.add({"Select", "Select", "Logic", Op::Select, Float(), {boolean, Float(), Float()}});
    for (auto op : {Op::Dot, Op::Cross, Op::Length, Op::Normalize, Op::Swizzle, Op::MatrixMultiply}) {
        auto v = Float(3);
        if (op == Op::MatrixMultiply)
            v = {BaseType::Float, 4, 4, SemanticTag::None, 0};
        r.add({opName(op), opName(op), "Vector", op, op == Op::Dot || op == Op::Length ? Float() : v,
               op == Op::Dot || op == Op::Cross || op == Op::MatrixMultiply ? std::vector<PinType>{v, v}
                                                                            : std::vector<PinType>{v}});
    }
    for (auto op : {Op::Constant, Op::Input, Op::Uniform, Op::CustomCode, Op::Subgraph})
        r.add({opName(op), opName(op), op == Op::CustomCode ? "Code" : "Parameters", op, Float(), {}});
    for (auto op : {Op::GetVar, Op::Sequence, Op::Break, Op::Continue, Op::Return, Op::Discard, Op::Barrier})
        r.add({opName(op), opName(op), "Control", op, Float(), {}});
    for (auto op : {Op::DeclareVar, Op::SetVar, Op::Output})
        r.add({opName(op), opName(op), "Control", op, Float(), {Float()}});
    for (auto op : {Op::If, Op::WhileLoop})
        r.add({opName(op), opName(op), "Control", op, Float(), {boolean}});
    r.add({"Switch", "Switch", "Control", Op::Switch, Float(), {integer}});
    r.add({"ForLoop", "For loop", "Control", Op::ForLoop, integer, {integer, integer, integer}});
    r.add({"ImageStore",
           "Image store",
           "Control",
           Op::ImageStore,
           Float(),
           {{BaseType::RWTexture2D, 1, 1, SemanticTag::None, 0}, Float(2), Float(4)}});
    r.add({"AtomicAdd",
           "Atomic add",
           "Control",
           Op::AtomicAdd,
           {BaseType::UInt, 1, 1, SemanticTag::None, 0},
           {{BaseType::Buffer, 1, 1, SemanticTag::None, 0},
            {BaseType::UInt, 1, 1, SemanticTag::None, 0},
            {BaseType::UInt, 1, 1, SemanticTag::None, 0}}});
    for (auto op : {Op::Sample, Op::SampleLevel, Op::SampleGrad}) {
        std::vector<PinType> p{{BaseType::Texture2D, 1, 1, SemanticTag::None, 0},
                               {BaseType::Sampler, 1, 1, SemanticTag::None, 0},
                               Float(2)};
        if (op == Op::SampleLevel)
            p.push_back(Float());
        if (op == Op::SampleGrad) {
            p.push_back(Float(2));
            p.push_back(Float(2));
        }
        r.add({opName(op), opName(op), "Texture", op, Float(4), p});
    }
    for (auto op : {Op::Ddx, Op::Ddy})
        r.add({opName(op), opName(op), "Texture", op, Float(), {Float()}});
    // Portable procedural/color nodes are library-style custom variants, independent of Generator.
    r.add({"NoiseHash", "Hash noise", "Procedural", Op::CustomCode, Float(), {Float(2)}});
    r.add({"ColorSrgbToLinear",
           "sRGB to linear",
           "Color",
           Op::Conversion,
           Float(3, SemanticTag::ColorLinear),
           {Float(3, SemanticTag::ColorSRGB)}});
    for (std::uint8_t lanes : {std::uint8_t(2), std::uint8_t(3), std::uint8_t(4)}) {
        auto t = Float(lanes);
        auto suffix = ".Float" + std::to_string(lanes);
        for (auto op : {Op::Add, Op::Subtract, Op::Multiply, Op::Divide, Op::Min, Op::Max, Op::Pow})
            r.add({opName(op) + suffix,
                   opName(op) + " float" + std::to_string(lanes),
                   "Vector",
                   op,
                   t,
                   {t, t}});
        for (auto op : {Op::Sin, Op::Cos, Op::Abs, Op::Sqrt, Op::Saturate, Op::Normalize})
            r.add({opName(op) + suffix, opName(op) + " float" + std::to_string(lanes), "Vector", op, t, {t}});
    }
}
} // namespace CyNodalGraphShader
