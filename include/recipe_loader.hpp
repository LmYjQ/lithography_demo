#pragma once

#include "domain.hpp"

#include <string>

namespace demo {

class RecipeLoader {
public:
    Recipe load(const std::string& path) const;

private:
    void validate(const Recipe& recipe) const;
};

}  // demo 命名空间结束
