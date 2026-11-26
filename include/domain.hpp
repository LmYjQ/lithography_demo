#pragma once

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace demo {

struct SimulationInfo {
    std::string label;
    std::string simulatedBehavior;
    std::string realWorldBehavior;
    std::string omittedComplexity;
};

struct Region {
    std::string id;
    int dieX{};
    int dieY{};
};

struct Recipe {
    std::string id;
    int version{};
    int waferRows{};
    int waferColumns{};
    int scanDurationMs{};
    int processingDurationMs{};
    double defectProbability{};
    int tickMs{100};
    std::uint64_t seed{};
    std::vector<Region> regions;
};

enum class StepType { Validate, Prepare, Align, Scan, Process, Finalize };
enum class StepState { Pending, Running, Completed, Failed };

struct Step {
    std::string id;
    StepType type{};
    std::string regionId;
    std::vector<std::string> dependencies;
    std::set<std::string> resources;
    int durationMs{};
    SimulationInfo simulation;
};

struct ExecutionPlan {
    std::string recipeId;
    int recipeVersion{};
    std::vector<Step> steps;
};

enum class CommandState { Accepted, Running, Completed, Failed, Unknown };

struct CommandHandle {
    std::string commandId;
};

struct Event {
    int timestampMs{};
    std::string category;
    std::string subject;
    std::string message;
};

struct FrameManifest {
    std::string frameId;
    std::string regionId;
    int sequence{};
    int width{};
    int height{};
    std::uint64_t checksum{};
};

struct DefectRecord {
    std::string defectId;
    std::string regionId;
    std::string frameId;
    int pixelX{};
    int pixelY{};
    double confidence{};
    double sizeNm{};
};

struct InspectionData {
    std::uint64_t seed{};
    std::vector<FrameManifest> frames;
    std::vector<DefectRecord> defects;
    SimulationInfo simulation;
};

inline std::string toString(StepState state) {
    switch (state) {
        case StepState::Pending: return "PENDING";
        case StepState::Running: return "RUNNING";
        case StepState::Completed: return "COMPLETED";
        case StepState::Failed: return "FAILED";
    }
    return "UNKNOWN";
}

inline std::string toString(CommandState state) {
    switch (state) {
        case CommandState::Accepted: return "ACCEPTED";
        case CommandState::Running: return "RUNNING";
        case CommandState::Completed: return "COMPLETED";
        case CommandState::Failed: return "FAILED";
        case CommandState::Unknown: return "UNKNOWN";
    }
    return "UNKNOWN";
}

}  // demo 命名空间结束
