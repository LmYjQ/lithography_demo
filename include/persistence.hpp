#pragma once

#include "domain.hpp"

#include <map>
#include <sqlite3.h>
#include <string>
#include <vector>

namespace demo {

struct PersistedStep {
    StepState state{StepState::Pending};
    int startedAtMs{};
};

struct Checkpoint {
    int clockMs{};
    std::map<std::string, PersistedStep> steps;
};

class Persistence {
public:
    explicit Persistence(const std::string& path);
    ~Persistence();
    Persistence(const Persistence&) = delete;
    Persistence& operator=(const Persistence&) = delete;

    void resetJob(const std::string& jobId);
    void saveCheckpoint(const std::string& jobId, int clockMs,
                        const std::map<std::string, StepState>& states,
                        const std::map<std::string, int>& startedAt);
    Checkpoint loadCheckpoint(const std::string& jobId) const;
    void appendEvent(const std::string& jobId, const Event& event);
    std::vector<Event> loadEvents(const std::string& jobId) const;
    void saveInspectionData(const std::string& jobId, const InspectionData& data);
    InspectionData loadInspectionData(const std::string& jobId) const;

private:
    sqlite3* database_{};
    void execute(const std::string& sql) const;
};

}  // demo 命名空间结束
