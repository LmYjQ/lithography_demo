#include "engine.hpp"
#include "device_ipc.hpp"
#include "export.hpp"
#include "plan_compiler.hpp"
#include "recipe_loader.hpp"
#include "synthetic_data.hpp"

#include <iomanip>
#include <cstdlib>
#include <iostream>
#include <memory>

int main(int argc, char** argv) {
    const std::string path = argc > 1 ? argv[1] : "config/demo-recipe.yaml";
    try {
        demo::RunOptions options;
        if (argc == 5 && std::string(argv[2]) == "--socket") {
            const std::string mode = argv[4];
            if (mode == "--crash") options.simulateCrashAtMs = 3000;
            else if (mode == "--resume") options.resume = true;
            else throw std::runtime_error("Unknown recovery mode: " + mode);
        }
        const demo::Recipe recipe = demo::RecipeLoader{}.load(path);
        const demo::ExecutionPlan plan = demo::PlanCompiler{}.compile(recipe);

        std::cout << "Recipe " << recipe.id << " v" << recipe.version
                  << " compiled to " << plan.steps.size() << " steps\n";
        std::cout << "Simulation boundary: deterministic timers and a mock command table "
                     "replace physical hardware.\n";

        std::unique_ptr<demo::IDeviceController> device;
        demo::SocketDeviceController* socketDevicePtr = nullptr;
        if (argc > 3 && std::string(argv[2]) == "--socket") {
            auto socketDevice = std::make_unique<demo::SocketDeviceController>(argv[3]);
            socketDevicePtr = socketDevice.get();
            if (!options.resume) socketDevice->injectQueryTimeoutOnce("CMD-R03");
            device = std::move(socketDevice);
            std::cout << "Communication boundary: Unix Domain Socket to an independent mock-device process.\n\n";
        } else {
            auto memoryDevice = std::make_unique<demo::MockDeviceController>();
            memoryDevice->injectQueryTimeoutOnce("CMD-R03");
            device = std::move(memoryDevice);
        }
        demo::Persistence persistence{"build/demo-state.db"};
        auto result = demo::RecipeEngine{*device, &persistence}.run(plan, recipe.tickMs, options);
        if (options.simulateCrashAtMs && !result.completed) {
            std::cout << "Engine fault injected at " << result.elapsedMs << " ms\n" << std::flush;
            std::_Exit(75);
        }
        if (options.resume) result.events = persistence.loadEvents(options.jobId);
        const auto inspection = demo::SyntheticDataGenerator{}.generate(recipe);
        persistence.saveInspectionData(options.jobId, inspection);
        demo::exportDashboardData("web/run-data.js", recipe, plan, result, inspection);
        for (const auto& event : result.events) {
            std::cout << '[' << std::setw(5) << event.timestampMs << " ms] "
                      << std::setw(6) << event.category << "  "
                      << std::setw(14) << event.subject << "  "
                      << event.message << '\n';
        }
        std::cout << "\nJob " << (result.completed ? "COMPLETED" : "FAILED")
                  << " in simulated " << result.elapsedMs << " ms\n";
        std::cout << "Dashboard data written to web/run-data.js\n";
        std::cout << "Synthetic payload: " << inspection.frames.size() << " frame manifests, "
                  << inspection.defects.size() << " defects (seed " << inspection.seed << ")\n";
        if (socketDevicePtr != nullptr) {
            std::cout << "IPC idempotency: CMD-R01=" << socketDevicePtr->submissionCount("CMD-R01")
                      << ", CMD-R02=" << socketDevicePtr->submissionCount("CMD-R02")
                      << ", CMD-R03=" << socketDevicePtr->submissionCount("CMD-R03")
                      << " submission each\n";
        }
        return result.completed ? 0 : 1;
    } catch (const std::exception& error) {
        std::cerr << "Error: " << error.what() << '\n';
        return 1;
    }
}
