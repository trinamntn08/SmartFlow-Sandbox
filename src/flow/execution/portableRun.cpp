#include "portableRun.h"

namespace smartflow
{
void detail::RunDispatch::start(RunSlot& slot)
{
    slot.phase = RunSlot::Running;
    ++active;
    reserved += slot.demand;
}

void detail::RunDispatch::release(RunSlot& slot)
{
    // Completion, including a cache hit, can make an earlier step runnable.
    cursor = 0;
    if (slot.phase == RunSlot::Running)
    {
        --active;
        reserved -= slot.demand;
    }
    slot.phase = RunSlot::Finished;
}

bool PortableRun::valid(int index) const
{
    return index >= 0 && index < count;
}

bool PortableRun::init(int size, int concurrency)
{
    if (count || size < 1 || size > maxNodes || concurrency < 1 || concurrency > maxNodes)
        return false;
    count = size;
    budget = concurrency;
    return true;
}

bool PortableRun::node(int index, int lightweight)
{
    if (compiled || !valid(index) || (lightweight != 0 && lightweight != 1))
        return false;
    entries[index].demand = 1 - lightweight;
    return true;
}

PortableRun::InputPort* PortableRun::lookup(int index, int port)
{
    for (int i{0}; i < declarations; ++i)
        if (ports[i].index == index && ports[i].port == port)
            return &ports[i];
    return nullptr;
}

bool PortableRun::input(int index, int port, int schema, int optional)
{
    if (compiled || (!typed && links) || !valid(index) || declarations == maxInputs)
        return false;
    if (schema <= 0 || port < 0 || port >= maxInputs || (optional != 0 && optional != 1) || lookup(index, port))
        return false;
    typed = true;
    ports[declarations++] = {index, port, schema, optional != 0, false};
    return true;
}

bool PortableRun::output(int index, int schema)
{
    if (compiled || (!typed && links) || !valid(index) || steps[index].schema || schema <= 0)
        return false;
    typed = true;
    steps[index].schema = schema;
    return true;
}

bool PortableRun::connect(int from, int to, int port, int stream)
{
    return connectChecked(from, to, port, stream) == Accepted;
}

PortableRun::ConnectionIssue PortableRun::connectChecked(int from, int to, int port, int stream)
{
    InputPort* target{lookup(to, port)};
    if (!target || !valid(from) || steps[from].schema != target->schema)
        return Incompatible;
    if (target->connected)
        return Occupied;
    if (!addEdge(from, to, target->optional, stream))
        return Rejected;
    target->connected = true;
    return Accepted;
}

bool PortableRun::missing(int index, int port) const
{
    for (int i{0}; i < declarations; ++i)
        if (ports[i].index == index && ports[i].port == port)
            return !ports[i].optional && !ports[i].connected;
    return false;
}

// Include the starting node only when an edge leads back to it. No heap or standard library in the Wasm build.
unsigned long long PortableRun::reachable(int index, bool reverse) const
{
    static_assert(maxNodes <= 64);
    unsigned long long reached{0};
    unsigned long long previous;
    do
    {
        previous = reached;
        for (int i{0}; i < links; ++i)
        {
            const int source{reverse ? inputs[i].to : inputs[i].from};
            const int destination{reverse ? inputs[i].from : inputs[i].to};
            if (source == index || (reached & (1ULL << source)))
                reached |= 1ULL << destination;
        }
    } while (previous != reached);
    return reached;
}

PortableRun::ConnectionIssue PortableRun::propose(int from, int to, int outputSchema, int inputSchema) const
{
    if (!valid(from) || !valid(to) || outputSchema <= 0 || outputSchema != inputSchema)
        return Incompatible;
    if (from == to || (reachable(to, false) & (1ULL << from)))
        return Cycle;
    return Accepted;
}

int PortableRun::cycleGroup(int index) const
{
    if (!valid(index))
        return -1;
    const unsigned long long downstream{reachable(index, false)};
    if (!(downstream & (1ULL << index)))
        return -1;
    const unsigned long long component{downstream & reachable(index, true)};
    for (int member{0}; member < count; ++member)
        if (component & (1ULL << member))
            return member;
    return -1;
}

bool PortableRun::edge(int from, int to, int optional, int stream)
{
    return !typed && addEdge(from, to, optional, stream);
}

bool PortableRun::addEdge(int from, int to, int optional, int stream)
{
    if (compiled || !valid(from) || !valid(to) || links == maxEdges || (optional != 0 && optional != 1))
        return false;
    if (stream)
    {
        if (stream != 1 || optional || steps[to].stream >= 0)
            return false;
        steps[to].stream = from;
    }
    else
        ++entries[to].pending;
    inputs[links++] = {from, to, optional != 0, stream != 0};
    return true;
}

bool PortableRun::compile()
{
    if (!count || compiled)
        return false;
    for (int i{0}; i < declarations; ++i)
        if (!ports[i].optional && !ports[i].connected)
            return false;
    int pending[maxNodes];
    int queued{0};
    for (int index{0}; index < count; ++index)
    {
        if (typed && !steps[index].schema)
            return false;
        pending[index] = entries[index].pending + (steps[index].stream >= 0);
        if (!pending[index])
            sorted[queued++] = index;
    }
    // Preserve insertion order for nodes and ports, including two ports fed by the same step.
    for (int rank{0}; rank < queued; ++rank)
        for (int link{0}; link < links; ++link)
        {
            const Input& input{inputs[link]};
            if (input.from != sorted[rank])
                continue;
            const int stream{steps[input.to].stream};
            if (stream >= 0 && !input.stream)
                steps[input.from].sideInput = true;
            if (--pending[input.to] == 0)
                sorted[queued++] = input.to;
        }
    if (queued != count)
        return false;

    // Prepare side inputs before starting a streaming pair when both are ready.
    int rank{0};
    for (int side{1}; side >= 0; --side)
        for (int index{0}; index < count; ++index)
            if (steps[sorted[index]].sideInput == (side != 0))
                priority[rank++] = sorted[index];
    compiled = true;
    return true;
}

int PortableRun::order(int rank) const
{
    return compiled && valid(rank) ? sorted[rank] : -1;
}

int PortableRun::state(int index) const
{
    if (!compiled || !valid(index))
        return -1;
    const detail::RunSlot::Phase phase{entries[index].phase};
    if (phase == detail::RunSlot::Finished)
        return steps[index].result;
    return phase == detail::RunSlot::Running ? Running : Waiting;
}

bool PortableRun::streamReady(int index) const
{
    const int producer{steps[index].stream};
    if (producer < 0 || state(producer) >= Success)
        return true;
    return !steps[index].blocked && steps[producer].published && progress(producer);
}

bool PortableRun::ready(int index) const
{
    return compiled && valid(index) && entries[index].ready() && streamReady(index);
}

int PortableRun::next()
{
    if (!compiled || cancelled)
        return -1;
    const int chosen{dispatch.next(entries, count, priority,
                                   [this](int index, int demand)
                                   {
                                       if (!streamReady(index))
                                           return false;
                                       if (!entries[index].demand || demand <= budget)
                                           return true;
                                       // A single heavy producer can share its slot with its streaming consumer.
                                       const int stream{steps[index].stream};
                                       return dispatch.reserved == 1 && stream >= 0 && entries[stream].demand &&
                                              state(stream) == Running;
                                   })};
    if (chosen >= 0)
        dispatch.start(entries[chosen]);
    return chosen;
}

bool PortableRun::progress(int index) const
{
    // A failed ancestor retracts every provisional result in the chain immediately.
    if (state(index) != Running)
        return false;
    while (index >= 0)
    {
        if (steps[index].blocked)
            return false;
        index = steps[index].stream;
    }
    return true;
}

bool PortableRun::partial(int index)
{
    if (!progress(index))
        return false;
    if (!steps[index].published)
    {
        steps[index].published = true;
        dispatch.cursor = 0;
    }
    return true;
}

bool PortableRun::finish(int index, int outcome)
{
    if (state(index) != Running || outcome < 0 || outcome > 3)
        return false;
    const int stream{steps[index].stream};
    if ((stream >= 0 && state(stream) < Success) || steps[index].blocked != (outcome == 3))
        return false;
    dispatch.release(entries[index]);
    steps[index].result = static_cast<State>(Success + outcome);
    for (int link{0}; link < links; ++link)
    {
        const Input& input{inputs[link]};
        if (input.from != index)
            continue;
        Step& target{steps[input.to]};
        if (!input.optional && outcome)
            target.blocked = true;
        if (!input.stream)
            entries[input.to].arrive();
    }
    return true;
}

bool PortableRun::cancel()
{
    if (!compiled || cancelled)
        return false;
    cancelled = true;
    for (int index{0}; index < count; ++index)
        if (state(index) <= Running)
        {
            dispatch.release(entries[index]);
            steps[index].result = Cancelled;
        }
    return true;
}
} // namespace smartflow

#ifdef __wasm__
// Each WebAssembly instance owns exactly one run. A superseded worker can only address its original instance.
namespace
{
smartflow::PortableRun session;
}

#define SMARTFLOW_EXPORT(name) extern "C" __attribute__((export_name(#name))) int name

SMARTFLOW_EXPORT(sf_version)()
{
    return smartflow::PortableRun::version;
}

SMARTFLOW_EXPORT(sf_max_nodes)()
{
    return smartflow::PortableRun::maxNodes;
}

SMARTFLOW_EXPORT(sf_max_edges)()
{
    return smartflow::PortableRun::maxEdges;
}

SMARTFLOW_EXPORT(sf_max_inputs)()
{
    return smartflow::PortableRun::maxInputs;
}

SMARTFLOW_EXPORT(sf_init)(int count, int concurrency)
{
    return session.init(count, concurrency);
}

SMARTFLOW_EXPORT(sf_node)(int index, int lightweight)
{
    return session.node(index, lightweight);
}

SMARTFLOW_EXPORT(sf_input)(int index, int port, int schema, int optional)
{
    return session.input(index, port, schema, optional);
}

SMARTFLOW_EXPORT(sf_output)(int index, int schema)
{
    return session.output(index, schema);
}

SMARTFLOW_EXPORT(sf_connect)(int from, int to, int port, int stream)
{
    return session.connect(from, to, port, stream);
}

SMARTFLOW_EXPORT(sf_connect_checked)(int from, int to, int port, int stream)
{
    return session.connectChecked(from, to, port, stream);
}

SMARTFLOW_EXPORT(sf_missing)(int index, int port)
{
    return session.missing(index, port);
}

SMARTFLOW_EXPORT(sf_propose)(int from, int to, int outputSchema, int inputSchema)
{
    return session.propose(from, to, outputSchema, inputSchema);
}

SMARTFLOW_EXPORT(sf_cycle_group)(int index)
{
    return session.cycleGroup(index);
}

SMARTFLOW_EXPORT(sf_edge)(int from, int to, int optional, int stream)
{
    return session.edge(from, to, optional, stream);
}

SMARTFLOW_EXPORT(sf_compile)()
{
    return session.compile();
}

SMARTFLOW_EXPORT(sf_order)(int rank)
{
    return session.order(rank);
}

SMARTFLOW_EXPORT(sf_ready)(int index)
{
    return session.ready(index);
}

SMARTFLOW_EXPORT(sf_next)()
{
    return session.next();
}

SMARTFLOW_EXPORT(sf_progress)(int index)
{
    return session.progress(index);
}

SMARTFLOW_EXPORT(sf_partial)(int index)
{
    return session.partial(index);
}

SMARTFLOW_EXPORT(sf_finish)(int index, int outcome)
{
    return session.finish(index, outcome);
}

SMARTFLOW_EXPORT(sf_state)(int index)
{
    return session.state(index);
}

SMARTFLOW_EXPORT(sf_cancel)()
{
    return session.cancel();
}
#endif
