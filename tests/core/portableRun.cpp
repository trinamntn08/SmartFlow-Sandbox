#include <smartflow/portableRun.h>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>

namespace
{
using smartflow::PortableRun;

void require(bool condition, int line)
{
    if (!condition)
    {
        std::fprintf(stderr, "Portable run check failed on line %d\n", line);
        std::exit(1);
    }
}

#define CHECK(expr) require((expr), __LINE__)

void countDouble(PortableRun& run, bool stop)
{
    CHECK(run.init(2, 1));
    CHECK(run.edge(0, 1, 0, 1));
    CHECK(run.compile());
    CHECK(run.next() == 0);
    CHECK(!run.ready(1) && run.next() == -1);
    std::vector<int> results;
    const auto publishCount{[&](int count)
                            {
                                if (!run.partial(0))
                                    return;
                                if (results.empty())
                                    CHECK(run.ready(1) && run.next() == 1);
                                CHECK(run.state(0) == PortableRun::Running && run.partial(1));
                                results.push_back(2 * count);
                                std::printf("Double %d while Count running\n", results.back());
                            }};
    for (int count{1}; count <= 3; ++count)
    {
        publishCount(count);
        CHECK(!run.finish(1, 0));
        if (stop && count == 1)
            CHECK(run.cancel());
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    if (stop)
    {
        CHECK(results == std::vector<int>{2});
        CHECK(!run.progress(0) && !run.partial(1) && !run.finish(0, 0));
        CHECK(run.state(0) == PortableRun::Cancelled && run.state(1) == PortableRun::Cancelled);
        std::puts("Stopped");
        return;
    }
    CHECK((results == std::vector<int>{2, 4, 6}));
    CHECK(run.progress(0) && run.finish(0, 0) && run.finish(1, 0));
    CHECK(run.state(1) == PortableRun::Success && run.next() == -1 && !run.partial(1));
}

void failure()
{
    PortableRun run;
    CHECK(run.init(4, 2));
    CHECK(run.edge(1, 0, 1, 0) && run.edge(1, 2, 0, 0));
    CHECK(run.compile() && run.order(0) == 1 && run.order(1) == 3);
    CHECK(run.next() == 1 && run.next() == 3);
    CHECK(run.finish(1, 1) && run.state(1) == PortableRun::Failed);
    CHECK(run.next() == 0 && run.next() == -1);
    CHECK(run.finish(0, 0) && run.finish(3, 0));
    CHECK(run.next() == 2 && !run.finish(2, 0) && run.finish(2, 3));
    CHECK(run.state(2) == PortableRun::Blocked && run.next() == -1);
    std::puts("Failed producer, optional and independent complete, required blocked");
}

void sideInput()
{
    PortableRun run;
    CHECK(run.init(4, 1));
    CHECK(run.node(3, 1));
    CHECK(run.edge(0, 2, 0, 1) && run.edge(1, 2, 0, 0));
    CHECK(run.compile());
    CHECK(run.next() == 1 && run.next() == 3 && run.next() == -1);
    CHECK(run.finish(1, 2) && run.finish(3, 0) && run.state(1) == PortableRun::Unavailable);
    CHECK(run.next() == 0 && run.partial(0) && !run.ready(2));
    CHECK(run.finish(0, 0) && run.next() == 2 && run.finish(2, 3));
}

void sharedProducer()
{
    PortableRun run;
    CHECK(run.init(2, 1));
    CHECK(run.edge(0, 1, 0, 1) && run.edge(0, 1, 0, 0));
    CHECK(run.compile() && run.next() == 0);
    CHECK(run.partial(0) && run.next() == -1);
    CHECK(run.finish(0, 0) && run.next() == 1 && run.finish(1, 0));
}

void retractedStream()
{
    PortableRun run;
    CHECK(run.init(4, 2));
    CHECK(run.node(2, 1));
    CHECK(run.edge(0, 1, 0, 1) && run.edge(1, 2, 0, 1) && run.edge(2, 3, 0, 1));
    CHECK(run.compile());
    for (int index{0}; index < 3; ++index)
        CHECK(run.next() == index && run.partial(index));
    CHECK(run.ready(3));
    CHECK(run.finish(0, 1));
    CHECK(!run.progress(1) && !run.partial(2) && !run.ready(3) && run.next() == -1);
    CHECK(!run.finish(1, 0) && run.finish(1, 3) && run.finish(2, 3));
    CHECK(run.next() == 3 && run.finish(3, 3));
}

void typedPorts()
{
    PortableRun run;
    CHECK(run.init(2, 1));
    CHECK(!run.output(0, 0) && run.output(0, 1) && run.output(1, 2));
    CHECK(!run.output(1, 1) && !run.edge(0, 1, 0, 0));
    CHECK(run.input(1, 0, 1, 0) && run.input(1, 1, 2, 1));
    CHECK(!run.input(1, 0, 1, 1) && !run.input(0, 1024, 1, 1));
    CHECK(!run.connect(0, 1, 1, 0) && !run.connect(0, 1, 2, 0) && !run.compile());
    CHECK(run.connect(0, 1, 0, 0) && !run.connect(0, 1, 0, 0));
    CHECK(run.compile() && !run.input(0, 0, 2, 1));
    CHECK(run.next() == 0 && run.finish(0, 0) && run.next() == 1 && run.finish(1, 0));
    PortableRun untyped;
    CHECK(untyped.init(2, 1) && untyped.edge(0, 1, 0, 0));
    CHECK(!untyped.input(1, 1, 1, 0) && !untyped.output(0, 1));
    PortableRun limit;
    CHECK(limit.init(2, 1) && limit.output(0, 1));
    for (int port{0}; port < 1024; ++port)
        CHECK(limit.input(0, port, 1, 1));
    CHECK(!limit.input(1, 0, 1, 1) && !limit.compile());
    CHECK(limit.output(1, 1) && limit.compile());
}

void invalid()
{
    PortableRun run;
    CHECK(!run.init(65, 1) && !run.init(0, 1) && !run.init(1, 0));
    CHECK(run.init(2, 1));
    CHECK(!run.edge(2, 0, 0, 0) && !run.node(-1, 0) && !run.edge(0, 1, 1, 1));
    CHECK(run.edge(0, 1, 0, 0) && run.edge(1, 0, 0, 0));
    CHECK(!run.compile() && run.next() == -1);
    PortableRun limits;
    CHECK(limits.init(64, 1));
    for (int edge{0}; edge < 256; ++edge)
        CHECK(limits.edge(0, 63, 0, 0));
    CHECK(!limits.edge(0, 63, 0, 0) && limits.compile());
    CHECK(!limits.node(1, 1) && !limits.edge(0, 2, 0, 0));
    CHECK(limits.next() == 0 && !limits.finish(0, 4) && limits.finish(0, 0));
    CHECK(limits.ready(63) && !limits.progress(64) && limits.state(-1) == -1);
}
} // namespace

int main()
{
    PortableRun old;
    countDouble(old, true);
    PortableRun current;
    countDouble(current, false);
    CHECK(!old.partial(0) && old.next() == -1 && current.state(0) == PortableRun::Success);
    failure();
    sideInput();
    sharedProducer();
    retractedStream();
    typedPorts();
    invalid();
}
