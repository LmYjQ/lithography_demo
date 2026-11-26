#include "export.hpp"

#include <fstream>
#include <iomanip>
#include <stdexcept>

namespace demo {
namespace {

std::string quote(const std::string& value) {
    std::string output = "\"";
    for (const char character : value) {
        switch (character) {
            case '\\': output += "\\\\"; break;
            case '"': output += "\\\""; break;
            case '\n': output += "\\n"; break;
            case '\r': output += "\\r"; break;
            case '\t': output += "\\t"; break;
            default: output += character;
        }
    }
    return output + "\"";
}

std::string stepType(StepType type) {
    switch (type) {
        case StepType::Validate: return "validate";
        case StepType::Prepare: return "prepare";
        case StepType::Align: return "align";
        case StepType::Scan: return "scan";
        case StepType::Process: return "process";
        case StepType::Finalize: return "finalize";
    }
    return "unknown";
}

template <typename Values, typename Writer>
void writeArray(std::ostream& output, const Values& values, Writer writer) {
    output << '[';
    bool first = true;
    for (const auto& value : values) {
        if (!first) output << ',';
        first = false;
        writer(value);
    }
    output << ']';
}

}  // 匿名命名空间结束

void exportDashboardData(const std::string& path, const Recipe& recipe,
                         const ExecutionPlan& plan, const RunResult& result,
                         const InspectionData& inspection) {
    std::ofstream output(path);
    if (!output) throw std::runtime_error("Cannot write dashboard data: " + path);
    output << "window.DEMO_DATA={";
    output << "recipe:{id:" << quote(recipe.id) << ",version:" << recipe.version
           << ",rows:" << recipe.waferRows << ",columns:" << recipe.waferColumns
           << ",scanDurationMs:" << recipe.scanDurationMs
           << ",processingDurationMs:" << recipe.processingDurationMs
           << ",defectProbability:" << recipe.defectProbability
           << ",seed:" << recipe.seed << "},";
    output << "regions:";
    writeArray(output, recipe.regions, [&](const Region& region) {
        output << "{id:" << quote(region.id) << ",x:" << region.dieX
               << ",y:" << region.dieY << '}';
    });
    output << ",steps:";
    writeArray(output, plan.steps, [&](const Step& step) {
        output << "{id:" << quote(step.id) << ",type:" << quote(stepType(step.type))
               << ",regionId:" << quote(step.regionId) << ",durationMs:" << step.durationMs
               << ",dependencies:";
        writeArray(output, step.dependencies,
                   [&](const std::string& value) { output << quote(value); });
        output << ",resources:";
        writeArray(output, step.resources,
                   [&](const std::string& value) { output << quote(value); });
        output << ",simulation:{label:" << quote(step.simulation.label)
               << ",simulated:" << quote(step.simulation.simulatedBehavior)
               << ",real:" << quote(step.simulation.realWorldBehavior)
               << ",omitted:" << quote(step.simulation.omittedComplexity) << "}}";
    });
    output << ",events:";
    writeArray(output, result.events, [&](const Event& event) {
        output << "{time:" << event.timestampMs << ",category:" << quote(event.category)
               << ",subject:" << quote(event.subject) << ",message:" << quote(event.message)
               << '}';
    });
    output << ",inspection:{seed:" << inspection.seed << ",simulation:{label:"
           << quote(inspection.simulation.label)
           << ",simulated:" << quote(inspection.simulation.simulatedBehavior)
           << ",real:" << quote(inspection.simulation.realWorldBehavior)
           << ",omitted:" << quote(inspection.simulation.omittedComplexity) << "},frames:";
    writeArray(output, inspection.frames, [&](const FrameManifest& frame) {
        output << "{id:" << quote(frame.frameId) << ",regionId:" << quote(frame.regionId)
               << ",sequence:" << frame.sequence << ",width:" << frame.width
               << ",height:" << frame.height << ",checksum:" << quote(std::to_string(frame.checksum)) << '}';
    });
    output << ",defects:";
    output << std::fixed << std::setprecision(3);
    writeArray(output, inspection.defects, [&](const DefectRecord& defect) {
        output << "{id:" << quote(defect.defectId) << ",regionId:" << quote(defect.regionId)
               << ",frameId:" << quote(defect.frameId) << ",x:" << defect.pixelX
               << ",y:" << defect.pixelY << ",confidence:" << defect.confidence
               << ",sizeNm:" << defect.sizeNm << '}';
    });
    output << '}';
    output << ",elapsedMs:" << result.elapsedMs << ",completed:"
           << (result.completed ? "true" : "false") << "};\n";
}

}  // demo 命名空间结束
