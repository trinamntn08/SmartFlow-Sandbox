#pragma once
#include <smartflow/types.h>
#include <exception>

namespace smartflow::runner
{
Object readRequest();
Object executeRequest(const Object& request);
void writeReport(const Object& report);
void writeError(const std::exception& error);
} // namespace smartflow::runner
