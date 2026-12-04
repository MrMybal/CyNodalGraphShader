---
id: imperative
title: Variables, branches and loops
description: Describe structured execution and combine pure expressions with ordered effects.
section: Guides
parent: graphs
order: 22
revision: 1
---

## Start an execution chain {#execution}

Set `graph.mode = ExecutionMode::Imperative` and assign `entry`. A node's `next` identifies its successor; `branches` hold structured regions. Do not create execution back edges: use a loop node instead.

Pure expressions remain pull-based. `GetVar` captures a local-variable read at the point where its consumer is evaluated. Writes and other effects are ordered by the execution chain.

```cpp
graph.mode = ExecutionMode::Imperative;
auto variable = graph.addVariable("Intensity", Float(), Value(0.0));
auto assignment = graph.add(Op::SetVar, Float(),
    {graph.constant(Value(0.75))});
graph.at(assignment).variable = variable;
graph.entry = assignment;
auto read = graph.add(Op::GetVar, Float());
graph.at(read).variable = variable;
graph.outputs["OutColor"] = read;
```

## Region conventions {#regions}

| Node | Configuration |
|---|---|
| `If` | One scalar bool input; `branches={then,else}` |
| `Switch` | Integer selector; `caseLabels`; case regions followed by default |
| `Sequence` | Regions executed in order |
| `ForLoop` | Start/end/step inputs; induction `variable`; one body region |
| `WhileLoop` | Bool condition reevaluated each iteration; one body region |
| `Output` | One value input; `symbol` names an output field |
| `Return` | Return the output structure, optionally setting its first field |

A zero region ID means an empty region. All variables have an initial value and function-local storage. `DeclareVar` may assign another value at its execution point.

## Bound loops {#loops}

The For loop captures its bounds and step at entry, excludes the end bound and uses the step's sign. A zero step runs no iterations. `Break` exits the applicable loop or switch; `Continue` advances the loop. `maxIterations` limits every loop and must fit the context's budget. `unroll` supplies a backend hint.

Required static bounds and maximum nesting depth are controlled by `GraphConstraintProfile`. A mutable value used in a condition is read again inside the appropriate region rather than cached across writes.

## Compute effects and derivatives {#effects}

`ImageStore` writes float4 values to a storage image. `AtomicAdd` operates on a uint buffer; its returned atomic value is not exposed by the standard node. `Barrier` synchronizes group memory and is allowed only in uniform Compute control flow.

Implicit texture derivatives are unsafe after divergent control transfers or inside non-uniform loops. Supply explicit gradients/LOD, or select the context's explicit-LOD policy with its mip-selection trade-off. See [generation and bindings](doc:generation#compute).
