#include "device_ipc.hpp"

#include <cerrno>
#include <cstring>
#include <stdexcept>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace demo {

SocketDeviceController::SocketDeviceController(std::string socketPath)
    : socketPath_(std::move(socketPath)) {}

std::string SocketDeviceController::request(const std::string& line) const {
    const int socketFd = ::socket(AF_UNIX, SOCK_STREAM, 0);
    if (socketFd < 0) throw std::runtime_error("create device IPC socket: " + std::string(std::strerror(errno)));
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    if (socketPath_.size() >= sizeof(address.sun_path)) {
        ::close(socketFd);
        throw std::runtime_error("device socket path is too long");
    }
    std::strncpy(address.sun_path, socketPath_.c_str(), sizeof(address.sun_path) - 1);
    if (::connect(socketFd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) < 0) {
        const auto message = std::string(std::strerror(errno));
        ::close(socketFd);
        throw std::runtime_error("connect device IPC: " + message);
    }
    const std::string payload = line + '\n';
    if (::write(socketFd, payload.data(), payload.size()) != static_cast<ssize_t>(payload.size())) {
        ::close(socketFd);
        throw std::runtime_error("write device IPC request");
    }
    std::string response;
    char buffer[256];
    while (true) {
        const auto count = ::read(socketFd, buffer, sizeof(buffer));
        if (count < 0) { ::close(socketFd); throw std::runtime_error("read device IPC response"); }
        if (count == 0) break;
        response.append(buffer, static_cast<std::size_t>(count));
        if (response.ends_with('\n')) break;
    }
    ::close(socketFd);
    if (!response.empty() && response.back() == '\n') response.pop_back();
    if (response.starts_with("ERROR ")) throw std::runtime_error(response.substr(6));
    return response;
}

CommandHandle SocketDeviceController::startScan(const std::string& commandId,
                                                 const std::string& regionId,
                                                 int nowMs, int durationMs) {
    const auto response = request("START " + commandId + " " + regionId + " " +
                                  std::to_string(nowMs) + " " + std::to_string(durationMs));
    if (response != "ACCEPTED") throw std::runtime_error("unexpected START response: " + response);
    return {commandId};
}

CommandState SocketDeviceController::queryCommand(const std::string& commandId, int nowMs) {
    const auto response = request("QUERY " + commandId + " " + std::to_string(nowMs));
    if (response == "ACCEPTED") return CommandState::Accepted;
    if (response == "RUNNING") return CommandState::Running;
    if (response == "COMPLETED") return CommandState::Completed;
    if (response == "FAILED") return CommandState::Failed;
    if (response == "UNKNOWN") return CommandState::Unknown;
    throw std::runtime_error("unexpected QUERY response: " + response);
}

void SocketDeviceController::injectQueryTimeoutOnce(const std::string& commandId) {
    if (request("INJECT_TIMEOUT " + commandId) != "OK") throw std::runtime_error("inject timeout failed");
}

int SocketDeviceController::submissionCount(const std::string& commandId) const {
    return std::stoi(request("COUNT " + commandId));
}

}  // demo 命名空间结束
