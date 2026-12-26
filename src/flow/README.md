# Graphs, registered steps, and reusable components

Flow is the C++ library the desktop workspace widget and command-line runner share. Its model reads a graph as nodes and wires. The graph supplies IDs, versions, connections, and parameter values. The registry supplies the step types, algorithm options, and code that runs them. Validation brings the two together and returns problems such as an unavailable algorithm, an unwired required input, or a connection that would make a loop.

For example, `scale` in the [number graph](../../examples/number.graph.json) asks for `number.scale` version 1 and picks `multiply-python` version 1. The registry gives Flow the definition of its `number` input and the implementation that performs the multiplication.

In [component.project.json](../../examples/component.project.json), the graph shows `source` feeding a single **Scale twice** node with ID `tool`. The file stores the definition in the project library. The reader attaches it to the node in memory. During a run, `tool.first` multiplies `7` by `3` in C++ and `tool.second` multiplies `21` by `2` in Python. The report exposes `42` under `tool`, and the timeline can show the two inner steps.

Component collapse refuses a cycle involving the new instance. Expansion preserves mapped wires and their annotations and refuses the edit if it cannot map an exposed connection. Edges identify their endpoints by node ID and port name. Algorithm and component identities use exact versions. [Component transforms](component.cpp) · [Typed graph references](graphTypes.h)

## Start reading here

- [`stepRegistry.cpp`](stepRegistry.cpp) shows how `Registry::add()` stores a step type with its implementations.
- [`validation.cpp`](validation.cpp) has `validate()` for the complete graph and `wireIssue()` for checking a proposed connection in the workspace widget.
- [`component.cpp`](component.cpp) has `collapsed()` and `expanded()` for editing a graph. [`componentDefinition.cpp`](componentDefinition.cpp) checks definitions. [`graphFlattening.cpp`](graphFlattening.cpp) prepares runnable steps with their component scopes.
- [`componentStorage.cpp`](componentStorage.cpp) attaches graph-level definitions to instances when reading and collects them into one list when writing a portable graph.

[Architecture walkthrough](../../docs/architecture.md#b7-a-run-end-to-end) · [Flow execution](execution/README.md) · [Saved documents](persistence/README.md)
