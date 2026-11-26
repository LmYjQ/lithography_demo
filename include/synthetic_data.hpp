#pragma once

#include "domain.hpp"

namespace demo {

class SyntheticDataGenerator {
public:
    InspectionData generate(const Recipe& recipe) const;
};

}  // demo 命名空间结束
