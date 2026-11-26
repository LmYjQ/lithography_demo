#pragma once

#include "domain.hpp"
#include "persistence.hpp"

#include <map>
#include <optional>

namespace demo {

class IDeviceController {
public:
    virtual CommandHandle startScan(const std::string& commandId,
                                    const std::string& regionId,
                                    int nowMs,
                                    int durationMs) = 0;
    virtual CommandState queryCommand(const std::string& commandId,
                                      int nowMs) = 0;
    virtual ~IDeviceController() = default;
};

class MockDeviceController final : public IDeviceController {
public:
    CommandHandle startScan(const std::string& commandId,
                            const std::string& regionId,
                            int nowMs,
                            int durationMs) override;
    CommandState queryCommand(const std::string& commandId,
                              int nowMs) override;
    int submissionCount(const std::string& commandId) const;
    void injectQueryTimeoutOnce(const std::string& commandId);

private:
    struct Command {
        std::string regionId;
        int submittedAtMs{};
        int completesAtMs{};
        int submissions{};
    };
    std::map<std::string, Command> commands_;
    std::set<std::string> timeoutOnce_;
    std::set<std::string> timeoutsTriggered_;
};

struct RunResult {
    bool completed{};
    int elapsedMs{};
    std::map<std::string, StepState> states;
    std::vector<Event> events;
};

struct RunOptions {
    std::string jobId{"JOB-DEMO-001"};
    bool resume{};
    std::optional<int> simulateCrashAtMs;
};

class RecipeEngine {
public:
    explicit RecipeEngine(IDeviceController& device, Persistence* persistence = nullptr)
        : device_(device), persistence_(persistence) {}
    RunResult run(const ExecutionPlan& plan, int tickMs,
                  const RunOptions& options = {});

private:
    IDeviceController& device_;
    Persistence* persistence_;
};

}  // demo 命名空间结束
