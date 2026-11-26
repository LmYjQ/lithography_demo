#include "plan_compiler.hpp"

namespace demo {
namespace {

SimulationInfo info(std::string label, std::string simulated,
                    std::string real, std::string omitted) {
    return {std::move(label), std::move(simulated), std::move(real),
            std::move(omitted)};
}

}  // 匿名命名空间结束

ExecutionPlan PlanCompiler::compile(const Recipe& recipe) const {
    ExecutionPlan plan{recipe.id, recipe.version, {}};
    plan.steps.push_back({"validate", StepType::Validate, "", {}, {}, 100,
        info("Recipe 校验", "检查一套固定且精简的 Demo Schema。",
             "生产系统会校验 Schema、单位、标定、权限和设备能力。",
             "未实现签名 Recipe、单位系统和硬件能力矩阵。")});
    plan.steps.push_back({"prepare", StepType::Prepare, "", {"validate"}, {"stage"}, 400,
        info("Wafer 准备", "通过确定性定时器模拟准备耗时。",
             "生产系统会协调 Wafer 搬运、真空系统和 Safety Interlock。",
             "未实现 Robot、真空动力学和 Safety PLC。")});
    plan.steps.push_back({"align", StepType::Align, "", {"prepare"}, {"stage"}, 500,
        info("Wafer 对准", "等待固定时间后报告对准完成。",
             "生产系统使用 Sensor 和图像算法建立坐标变换。",
             "未实现 Sensor 噪声、标定不确定性和坐标变换。")});

    std::string previousScan = "align";
    std::vector<std::string> processingSteps;
    for (const auto& region : recipe.regions) {
        const std::string scanId = "scan_" + region.id;
        const std::string processId = "process_" + region.id;
        plan.steps.push_back({scanId, StepType::Scan, region.id, {previousScan},
            {"stage", "ebeam", "detector"}, recipe.scanDurationMs,
            info("扫描通信", "基础模式使用进程内调用；IPC 模式通过 Unix Domain Socket 连接独立 mock-device 进程。",
                 "生产系统通常使用 IPC、Fieldbus 或 Vendor API，并包含 ACK、Telemetry 和硬件时序。",
                 "未实现网络丢包、生产协议帧、时钟同步、Real-time Bus 和 Safety Interlock。")});
        plan.steps.push_back({processId, StepType::Process, region.id, {scanId},
            {"gpu"}, recipe.processingDurationMs,
            info("图像处理", "使用定时器模拟计算，然后显示由 seed 生成的缺陷记录。",
                 "生产系统消费 Detector Frame，并执行配准和经过验证的检测算法。",
                 "未实现图像 Payload、GPU Kernel、模型验证和量测精度。")});
        previousScan = scanId;
        processingSteps.push_back(processId);
    }
    plan.steps.push_back({"finalize", StepType::Finalize, "", processingSteps, {}, 100,
        info("结果收尾", "检查所有 Demo Step 是否完成。",
             "生产系统会验证 Frame Manifest、结果持久化和可追溯性要求。",
             "未实现生产数据库、完整 checksum 策略、Retention Policy 和 MES Export。")});
    return plan;
}

}  // demo 命名空间结束
