#pragma once

#include "engine.hpp"

#include <string>

namespace demo {

class SocketDeviceController final : public IDeviceController {
public:
    explicit SocketDeviceController(std::string socketPath);
    CommandHandle startScan(const std::string& commandId, const std::string& regionId,
                            int nowMs, int durationMs) override;
    CommandState queryCommand(const std::string& commandId, int nowMs) override;
    void injectQueryTimeoutOnce(const std::string& commandId);
    int submissionCount(const std::string& commandId) const;

private:
    std::string socketPath_;
    std::string request(const std::string& line) const;
};

}  // demo 命名空间结束
