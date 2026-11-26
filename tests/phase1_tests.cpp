#include "engine.hpp"
#include "export.hpp"
#include "plan_compiler.hpp"
#include "recipe_loader.hpp"
#include "synthetic_data.hpp"

#include <algorithm>
#include <iostream>
#include <stdexcept>

namespace {

void require(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}

int eventTime(const std::vector<demo::Event>& events, const std::string& subject,
              const std::string& messagePrefix) {
    const auto iterator = std::find_if(events.begin(), events.end(), [&](const auto& event) {
        return event.subject == subject && event.message.starts_with(messagePrefix);
    });
    if (iterator == events.end()) throw std::runtime_error("missing event for " + subject);
    return iterator->timestampMs;
}

}  // 匿名命名空间结束

int main() {
    try {
        const auto recipe = demo::RecipeLoader{}.load("config/demo-recipe.yaml");
        const auto plan = demo::PlanCompiler{}.compile(recipe);
        require(plan.steps.size() == 10, "3 regions should compile to 10 steps");

        demo::MockDeviceController device;
        const auto result = demo::RecipeEngine{device}.run(plan, recipe.tickMs);
        require(result.completed, "normal run should complete");
        require(device.submissionCount("CMD-R01") == 1, "R01 must be submitted once");
        require(device.submissionCount("CMD-R02") == 1, "R02 must be submitted once");
        require(device.submissionCount("CMD-R03") == 1, "R03 must be submitted once");

        const int processR01Start = eventTime(result.events, "process_R01", "RUNNING");
        const int scanR02Start = eventTime(result.events, "scan_R02", "RUNNING");
        require(processR01Start == scanR02Start,
                "processing R01 and scanning R02 should start together");
        const int scanR01Complete = eventTime(result.events, "scan_R01", "COMPLETED");
        require(scanR02Start >= scanR01Complete, "scans must not overlap");

        const auto scan = std::find_if(plan.steps.begin(), plan.steps.end(),
            [](const auto& step) { return step.id == "scan_R01"; });
        require(scan != plan.steps.end() && !scan->simulation.realWorldBehavior.empty(),
                "steps should carry simulation hover metadata");

        std::cout << "PASS phase1: compile, resource scheduling, mock commands, metadata\n";

        demo::Persistence persistence{"build/test-state.db"};
        demo::MockDeviceController timeoutDevice;
        timeoutDevice.injectQueryTimeoutOnce("CMD-R02");
        const auto timeoutResult = demo::RecipeEngine{timeoutDevice, &persistence}.run(
            plan, recipe.tickMs, {.jobId = "JOB-TIMEOUT"});
        require(timeoutResult.completed, "timeout run should reconcile and complete");
        require(timeoutDevice.submissionCount("CMD-R02") == 1,
                "unknown status must not cause duplicate scan submission");
        require(std::any_of(timeoutResult.events.begin(), timeoutResult.events.end(),
            [](const auto& event) { return event.message.starts_with("STATUS_UNKNOWN"); }),
            "timeout should be visible as STATUS_UNKNOWN");

        demo::MockDeviceController crashDevice;
        auto crashed = demo::RecipeEngine{crashDevice, &persistence}.run(
            plan, recipe.tickMs,
            {.jobId = "JOB-CRASH", .resume = false, .simulateCrashAtMs = 2100});
        require(!crashed.completed, "first engine instance should simulate a crash");
        auto resumed = demo::RecipeEngine{crashDevice, &persistence}.run(
            plan, recipe.tickMs, {.jobId = "JOB-CRASH", .resume = true});
        require(resumed.completed, "resumed engine should complete");
        require(crashDevice.submissionCount("CMD-R01") == 1,
                "committed scan must not repeat after restart");
        require(crashDevice.submissionCount("CMD-R02") == 1,
                "in-flight scan must be reconciled, not resubmitted");
        require(!persistence.loadEvents("JOB-CRASH").empty(),
                "event journal should survive engine restart");
        const auto inspection = demo::SyntheticDataGenerator{}.generate(recipe);
        const auto repeated = demo::SyntheticDataGenerator{}.generate(recipe);
        require(inspection.frames.size() == recipe.regions.size() * 12,
                "each region should have 12 synthetic frame manifests");
        require(!inspection.defects.empty(), "configured seed should generate visible defects");
        require(inspection.defects.size() == repeated.defects.size() &&
                inspection.frames.front().checksum == repeated.frames.front().checksum,
                "same seed should reproduce the same inspection payload");
        persistence.saveInspectionData("JOB-DATA", inspection);
        const auto loadedInspection = persistence.loadInspectionData("JOB-DATA");
        require(loadedInspection.seed == inspection.seed &&
                loadedInspection.frames.size() == inspection.frames.size() &&
                loadedInspection.defects.size() == inspection.defects.size(),
                "SQLite should round-trip synthetic inspection data");
        demo::exportDashboardData("build/test-run-data.js", recipe, plan, timeoutResult, inspection);
        std::cout << "PASS phase2: SQLite checkpoint, timeout reconciliation, crash resume\n";
        std::cout << "PASS phase4: deterministic frames, defects, persistence, dashboard export\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
