#pragma once

#include "domain.hpp"

namespace demo {

class PlanCompiler {
public:
    ExecutionPlan compile(const Recipe& recipe) const;
};

}  // demo 命名空间结束
