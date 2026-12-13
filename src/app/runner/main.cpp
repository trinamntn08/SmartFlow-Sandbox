#include "runnerRequest.h"
#include <QCoreApplication>

int main(int argc, char** argv)
{
    namespace runner = smartflow::runner;
    QCoreApplication app{argc, argv};
    try
    {
        const smartflow::Object request{runner::readRequest()};
        const smartflow::Object report{runner::executeRequest(request)};
        runner::writeReport(report);
        return 0;
    }
    catch (const std::exception& error)
    {
        runner::writeError(error);
        return 2;
    }
}
