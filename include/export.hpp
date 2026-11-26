#pragma once

#include "domain.hpp"
#include "engine.hpp"

#include <string>

namespace demo {

void exportDashboardData(const std::string& path, const Recipe& recipe,
                         const ExecutionPlan& plan, const RunResult& result,
                         const InspectionData& inspection);

}  // demo 命名空间结束
