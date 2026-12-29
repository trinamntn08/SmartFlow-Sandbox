#pragma once

namespace smartflow
{
namespace detail
{
/// @brief Shared dependency and capacity accounting for both host adapters.
struct RunSlot
{
    enum Phase
    {
        Waiting,
        Running,
        Finished
    };

    int pending{0};
    int demand{1};
    Phase phase{Waiting};

    bool ready() const
    {
        return phase == Waiting && pending == 0;
    }

    bool arrive()
    {
        return phase == Waiting && --pending == 0;
    }
};

class RunDispatch
{
  public:
    int cursor{0};
    int active{0};
    int reserved{0};

    template <class Allowed> int next(const RunSlot* entries, int count, const int* priority, Allowed allowed)
    {
        while (cursor < count)
        {
            const int index{priority ? priority[cursor] : cursor};
            ++cursor;
            const RunSlot& slot{entries[index]};
            if (slot.ready() && allowed(index, reserved + slot.demand))
                return index;
        }
        return -1;
    }

    void start(RunSlot& slot);
    void release(RunSlot& slot);
};
} // namespace detail

/// @brief Single-use coordinator for externally executed operations. Hosts retain all payloads and serialize events.
class PortableRun
{
  public:
    static constexpr int version{1};
    static constexpr int maxNodes{64};
    static constexpr int maxEdges{256};
    static constexpr int maxInputs{1024};

    enum State
    {
        Waiting,
        Running,
        Success,
        Failed,
        Unavailable,
        Blocked,
        Cancelled
    };

    enum ConnectionIssue
    {
        Accepted,
        Incompatible,
        Occupied,
        Cycle,
        Rejected
    };

    // Node indices are dense and zero-based. Every node defaults to a single unit of capacity.
    bool init(int count, int concurrency);
    bool node(int index, int lightweight);
    // Declare one output per step and its inputs with positive schema IDs, then connect compatible ports.
    // Port indices are zero-based and local to the target. An input may only be connected once.
    bool input(int index, int port, int schema, int optional);
    bool output(int index, int schema);
    bool connect(int from, int to, int port, int stream);
    // As connect, but returns a reason. Compilation checks the graph for cycles after all edges are added.
    ConnectionIssue connectChecked(int from, int to, int port, int stream);
    bool missing(int index, int port) const;
    // Check an editor draft without changing it. The caller supplies endpoint schemas and may replace a wire.
    ConnectionIssue propose(int from, int to, int outputSchema, int inputSchema) const;
    // Lowest node index in this cyclic component, or -1 if the node is not on a cycle.
    int cycleGroup(int index) const;
    // For hosts with prevalidated ports. Cannot be combined with typed declarations.
    bool edge(int from, int to, int optional, int stream);
    bool compile();
    int order(int rank) const;
    bool ready(int index) const;
    // Claims one step or returns -1. Blocked requests let the host produce a diagnostic without invoking an operation.
    int next();
    bool progress(int index) const;
    bool partial(int index);
    // Outcome is 0 for success, 1 for failure, 2 for unavailable or 3 for blocked.
    bool finish(int index, int outcome);
    int state(int index) const;
    bool cancel();

  private:
    struct InputPort
    {
        int index;
        int port;
        int schema;
        bool optional;
        bool connected;
    };

    struct Input
    {
        int from;
        int to;
        bool optional;
        bool stream;
    };

    struct Step
    {
        int stream{-1};
        int schema{0};
        bool published{false};
        bool blocked{false};
        bool sideInput{false};
        State result{Waiting};
    };

    bool valid(int index) const;
    unsigned long long reachable(int index, bool reverse) const;
    InputPort* lookup(int index, int port);
    bool addEdge(int from, int to, int optional, int stream);
    bool streamReady(int index) const;
    int count{0};
    int budget{0};
    int links{0};
    int declarations{0};
    bool typed{false};
    InputPort ports[maxInputs]{};
    bool compiled{false};
    bool cancelled{false};
    detail::RunDispatch dispatch;
    detail::RunSlot entries[maxNodes];
    Step steps[maxNodes];
    Input inputs[maxEdges]{};
    int sorted[maxNodes]{};
    int priority[maxNodes]{};
};
} // namespace smartflow
