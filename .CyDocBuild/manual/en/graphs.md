---
id: graphs
title: Graph documents and editing
description: Manage typed nodes, connections, serialization, undo and reusable subgraphs.
section: Guides
parent: overview
order: 20
revision: 1
---

## Own a graph document {#model}

`NodeGraph` owns nodes, pins, links, variables, groups and reroutes. `NodeId`, `PinId` and `VariableId` are 64-bit identifiers. Use `add`, `constant`, `input`, `uniform` and `addVariable` to allocate IDs consistently. `at(id)` retrieves a node for configuration.

A node's `inputs` contain source node IDs in argument order. Its `inputTypes` describe the types expected by those arguments; its pins carry the corresponding visual connection metadata. `outputs` maps the public output field names to root values.

## Connect values {#connections}

Use `connect` or `connectPins` to reject cycles and incompatible numeric shapes before committing a connection. Pass a conversion callback for semantic or host-specific types:

```cpp
std::string error;
bool connected = graph.connect(source, destination, inputIndex, error,
    [&](PinType from, PinType to) {
        return generator.conversions.find(from, to).has_value();
    });
```

Keep `inputTypes` and the input pin's type consistent when defining a custom node contract. The generator inserts explicit conversions during lowering. A graph may contain incomplete, disconnected draft nodes; generation begins from its active roots and execution entry.

## Save and undo {#documents}

`serialize(graph)` returns deterministic, versioned JSON. `deserialize(json, destination, error)` replaces the destination only after a successful parse. It rejects unsupported schemas and broken references. IDs are stored as strings so JSON readers preserve values above 2^53.

`CommandStack::edit` applies a mutation to a graph copy and records a snapshot. Call `undo` and `redo` to traverse its history. Editing after an undo replaces the old redo branch. Graph copies clone their subgraphs, so history entries do not share mutable child documents.

```cpp
CommandStack history;
history.edit(graph, [](NodeGraph& next) {
    next.name = "Surface material";
});
history.undo();
history.redo();
```

## Reuse a subgraph {#subgraphs}

Store a child graph in `graph.subgraphs[name]`. The child is a Dataflow graph with one output. Its `Input` nodes define parameters in node-ID order. Create an `Op::Subgraph` node in the parent, set its `symbol` to that name and supply its arguments.

Subgraphs are lowered into their caller. Recursive graphs and imperative effects in a child graph are rejected. Use [Imperative regions](doc:imperative#execution) for ordered control flow in the parent document.
