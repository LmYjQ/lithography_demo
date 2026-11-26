#include "recipe_loader.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <set>
#include <stdexcept>

namespace demo {
namespace {

std::string trim(std::string value) {
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const auto last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last - first + 1);
}

std::string valueAfterColon(const std::string& line) {
    const auto position = line.find(':');
    if (position == std::string::npos) {
        throw std::runtime_error("Invalid recipe line: " + line);
    }
    return trim(line.substr(position + 1));
}

std::pair<int, int> parseDie(const std::string& value) {
    const auto left = value.find('[');
    const auto comma = value.find(',');
    const auto right = value.find(']');
    if (left == std::string::npos || comma == std::string::npos ||
        right == std::string::npos) {
        throw std::runtime_error("Invalid die coordinate: " + value);
    }
    return {std::stoi(trim(value.substr(left + 1, comma - left - 1))),
            std::stoi(trim(value.substr(comma + 1, right - comma - 1)))};
}

}  // 匿名命名空间结束

Recipe RecipeLoader::load(const std::string& path) const {
    std::ifstream input(path);
    if (!input) throw std::runtime_error("Cannot open recipe: " + path);

    Recipe recipe;
    std::string section;
    Region* currentRegion = nullptr;
    std::string rawLine;
    while (std::getline(input, rawLine)) {
        const auto line = trim(rawLine);
        if (line.empty() || line.starts_with('#')) continue;

        if (line == "wafer:" || line == "acquisition:" ||
            line == "processing:" || line == "simulation:") {
            section = line.substr(0, line.size() - 1);
            currentRegion = nullptr;
            continue;
        }
        if (line == "inspection_regions:") {
            section = "regions";
            currentRegion = nullptr;
            continue;
        }
        if (line.starts_with("- id:")) {
            recipe.regions.push_back(Region{valueAfterColon(line), 0, 0});
            currentRegion = &recipe.regions.back();
            continue;
        }
        if (line.starts_with("die:")) {
            if (currentRegion == nullptr) {
                throw std::runtime_error("die must follow a region id");
            }
            const auto [x, y] = parseDie(valueAfterColon(line));
            currentRegion->dieX = x;
            currentRegion->dieY = y;
            continue;
        }

        const auto value = valueAfterColon(line);
        if (line.starts_with("recipe_id:")) recipe.id = value;
        else if (line.starts_with("version:")) recipe.version = std::stoi(value);
        else if (section == "wafer" && line.starts_with("rows:")) recipe.waferRows = std::stoi(value);
        else if (section == "wafer" && line.starts_with("columns:")) recipe.waferColumns = std::stoi(value);
        else if (section == "acquisition" && line.starts_with("scan_duration_ms:")) recipe.scanDurationMs = std::stoi(value);
        else if (section == "processing" && line.starts_with("duration_ms:")) recipe.processingDurationMs = std::stoi(value);
        else if (section == "processing" && line.starts_with("defect_probability:")) recipe.defectProbability = std::stod(value);
        else if (section == "simulation" && line.starts_with("tick_ms:")) recipe.tickMs = std::stoi(value);
        else if (section == "simulation" && line.starts_with("seed:")) recipe.seed = std::stoull(value);
        else throw std::runtime_error("Unsupported recipe field: " + line);
    }

    validate(recipe);
    return recipe;
}

void RecipeLoader::validate(const Recipe& recipe) const {
    if (recipe.id.empty()) throw std::runtime_error("recipe_id is required");
    if (recipe.version <= 0) throw std::runtime_error("version must be positive");
    if (recipe.waferRows <= 0 || recipe.waferColumns <= 0) {
        throw std::runtime_error("wafer dimensions must be positive");
    }
    if (recipe.scanDurationMs <= 0 || recipe.processingDurationMs <= 0 || recipe.tickMs <= 0) {
        throw std::runtime_error("durations and tick_ms must be positive");
    }
    if (recipe.defectProbability < 0.0 || recipe.defectProbability > 1.0) {
        throw std::runtime_error("defect_probability must be in [0, 1]");
    }
    if (recipe.regions.empty()) throw std::runtime_error("at least one region is required");

    std::set<std::string> ids;
    for (const auto& region : recipe.regions) {
        if (region.id.empty() || !ids.insert(region.id).second) {
            throw std::runtime_error("region ids must be non-empty and unique");
        }
        if (region.dieX < 0 || region.dieX >= recipe.waferColumns ||
            region.dieY < 0 || region.dieY >= recipe.waferRows) {
            throw std::runtime_error("region " + region.id + " is outside wafer grid");
        }
    }
}

}  // demo 命名空间结束
