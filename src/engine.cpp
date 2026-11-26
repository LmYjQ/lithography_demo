#include "engine.hpp"

#include <algorithm>
#include <stdexcept>

namespace demo {

CommandHandle MockDeviceController::startScan(const std::string& commandId,
                                               const std::string& regionId,
                                               int nowMs,
                                               int durationMs) {
    auto [iterator, inserted] = commands_.try_emplace(
        commandId, Command{regionId, nowMs, nowMs + durationMs, 0});
    iterator->second.submissions++;
    if (!inserted && iterator->second.regionId != regionId) {
        throw std::runtime_error("commandId reused for a different region");
    }
    return {commandId};
}

CommandState MockDeviceController::queryCommand(const std::string& commandId,
                                                 int nowMs) {
    if (timeoutOnce_.contains(commandId) && !timeoutsTriggered_.contains(commandId)) {
        timeoutsTriggered_.insert(commandId);
        throw std::runtime_error("simulated communication timeout");
    }
    const auto iterator = commands_.find(commandId);
    if (iterator == commands_.end()) return CommandState::Unknown;
    if (nowMs >= iterator->second.completesAtMs) return CommandState::Completed;
    if (nowMs > iterator->second.submittedAtMs) return CommandState::Running;
    return CommandState::Accepted;
}

void MockDeviceController::injectQueryTimeoutOnce(const std::string& commandId) {
    timeoutOnce_.insert(commandId);
}

int MockDeviceController::submissionCount(const std::string& commandId) const {
    const auto iterator = commands_.find(commandId);
    return iterator == commands_.end() ? 0 : iterator->second.submissions;
}

RunResult RecipeEngine::run(const ExecutionPlan& plan, int tickMs,
                            const RunOptions& options) {
    if (tickMs <= 0) throw std::runtime_error("tickMs must be positive");

    std::map<std::string, StepState> states;
    std::map<std::string, int> startedAt;
    std::set<std::string> heldResources;
    std::vector<Event> events;
    for (const auto& step : plan.steps) states[step.id] = StepState::Pending;

    int nowMs = 0;
    if (persistence_ != nullptr) {
        if (!options.resume) {
            persistence_->resetJob(options.jobId);
        } else {
            const auto checkpoint = persistence_->loadCheckpoint(options.jobId);
            nowMs = checkpoint.clockMs;
            for (const auto& [stepId, persisted] : checkpoint.steps) {
                if (!states.contains(stepId)) continue;
                states[stepId] = persisted.state;
                startedAt[stepId] = persisted.startedAtMs;
            }
            for (const auto& step : plan.steps) {
                if (states[step.id] == StepState::Running && step.type != StepType::Scan) {
                    states[step.id] = StepState::Pending;
                    startedAt.erase(step.id);
                }
                if (states[step.id] == StepState::Running) {
                    heldResources.insert(step.resources.begin(), step.resources.end());
                }
            }
        }
    }

    auto dependenciesComplete = [&](const Step& step) {
        return std::all_of(step.dependencies.begin(), step.dependencies.end(),
            [&](const std::string& id) { return states.at(id) == StepState::Completed; });
    };
    auto resourcesAvailable = [&](const Step& step) {
        return std::none_of(step.resources.begin(), step.resources.end(),
            [&](const std::string& resource) { return heldResources.contains(resource); });
    };
    auto emit = [&](int now, std::string category, std::string subject, std::string message) {
        Event event{now, std::move(category), std::move(subject), std::move(message)};
        events.push_back(event);
        if (persistence_ != nullptr) persistence_->appendEvent(options.jobId, event);
    };

    if (options.resume) {
        emit(nowMs, "recovery", options.jobId,
             "RECOVERING checkpoint loaded; reconciling in-flight commands");
    }
    constexpr int maxRuntimeMs = 60 * 60 * 1000;
    while (nowMs <= maxRuntimeMs) {
        for (const auto& step : plan.steps) {
            if (states.at(step.id) != StepState::Running) continue;
            bool completed = false;
            if (step.type == StepType::Scan) {
                const auto commandId = "CMD-" + step.regionId;
                try {
                    const auto status = device_.queryCommand(commandId, nowMs);
                    completed = status == CommandState::Completed;
                    if (options.resume) {
                        emit(nowMs, "recovery", commandId,
                             "RECONCILED device state=" + toString(status));
                    }
                } catch (const std::exception& error) {
                    emit(nowMs, "recovery", commandId,
                         std::string("STATUS_UNKNOWN: ") + error.what() +
                         "; will query again without resubmitting");
                }
            } else {
                completed = nowMs - startedAt.at(step.id) >= step.durationMs;
            }
            if (completed) {
                states[step.id] = StepState::Completed;
                for (const auto& resource : step.resources) heldResources.erase(resource);
                emit(nowMs, "step", step.id, "COMPLETED resources released");
                if (persistence_ != nullptr) {
                    persistence_->saveCheckpoint(options.jobId, nowMs, states, startedAt);
                    emit(nowMs, "checkpoint", step.id, "COMMITTED");
                }
            }
        }

        for (const auto& step : plan.steps) {
            if (states.at(step.id) != StepState::Pending ||
                !dependenciesComplete(step) || !resourcesAvailable(step)) continue;
            states[step.id] = StepState::Running;
            startedAt[step.id] = nowMs;
            heldResources.insert(step.resources.begin(), step.resources.end());
            emit(nowMs, "step", step.id, "RUNNING resources acquired");
            if (step.type == StepType::Scan) {
                const auto commandId = "CMD-" + step.regionId;
                device_.startScan(commandId, step.regionId, nowMs, step.durationMs);
                emit(nowMs, "device", commandId, "ACCEPTED region=" + step.regionId);
            }
            if (persistence_ != nullptr) {
                persistence_->saveCheckpoint(options.jobId, nowMs, states, startedAt);
            }
        }

        const bool allComplete = std::all_of(states.begin(), states.end(),
            [](const auto& entry) { return entry.second == StepState::Completed; });
        if (allComplete) return {true, nowMs, states, events};
        if (options.simulateCrashAtMs.has_value() &&
            nowMs >= options.simulateCrashAtMs.value()) {
            if (persistence_ != nullptr) {
                persistence_->saveCheckpoint(options.jobId, nowMs, states, startedAt);
            }
            emit(nowMs, "engine", options.jobId,
                 "SIMULATED_CRASH checkpoint retained; device continues independently");
            return {false, nowMs, states, events};
        }
        nowMs += tickMs;
    }
    return {false, nowMs, states, events};
}

}  // demo 命名空间结束
