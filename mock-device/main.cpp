#include "engine.hpp"

#include <cerrno>
#include <cstring>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace {

std::string handle(demo::MockDeviceController& device, const std::string& request) {
    std::istringstream input(request);
    std::string operation;
    input >> operation;
    try {
        if (operation == "START") {
            std::string commandId, regionId; int nowMs = 0, durationMs = 0;
            input >> commandId >> regionId >> nowMs >> durationMs;
            device.startScan(commandId, regionId, nowMs, durationMs);
            return "ACCEPTED";
        }
        if (operation == "QUERY") {
            std::string commandId; int nowMs = 0; input >> commandId >> nowMs;
            return demo::toString(device.queryCommand(commandId, nowMs));
        }
        if (operation == "INJECT_TIMEOUT") {
            std::string commandId; input >> commandId; device.injectQueryTimeoutOnce(commandId); return "OK";
        }
        if (operation == "COUNT") {
            std::string commandId; input >> commandId; return std::to_string(device.submissionCount(commandId));
        }
        return "ERROR unknown operation";
    } catch (const std::exception& error) {
        return std::string("ERROR ") + error.what();
    }
}

}  // 匿名命名空间结束

int main(int argc, char** argv) {
    const std::string path = argc > 1 ? argv[1] : "/tmp/recipe-engine-device.sock";
    sockaddr_un address{};
    if (path.size() >= sizeof(address.sun_path)) {
        std::cerr << "Socket path too long\n"; return 1;
    }
    ::unlink(path.c_str());
    const int server = ::socket(AF_UNIX, SOCK_STREAM, 0);
    if (server < 0) { std::cerr << std::strerror(errno) << '\n'; return 1; }
    address.sun_family = AF_UNIX;
    std::strncpy(address.sun_path, path.c_str(), sizeof(address.sun_path) - 1);
    if (::bind(server, reinterpret_cast<sockaddr*>(&address), sizeof(address)) < 0 || ::listen(server, 8) < 0) {
        std::cerr << std::strerror(errno) << '\n'; ::close(server); return 1;
    }
    std::cout << "Mock device listening on " << path << '\n' << std::flush;
    demo::MockDeviceController device;
    while (true) {
        const int client = ::accept(server, nullptr, nullptr);
        if (client < 0) continue;
        char buffer[512]{};
        const auto count = ::read(client, buffer, sizeof(buffer) - 1);
        const auto response = count > 0 ? handle(device, std::string(buffer, static_cast<std::size_t>(count)))
                                        : "ERROR empty request";
        const auto payload = response + '\n';
        static_cast<void>(::write(client, payload.data(), payload.size()));
        ::close(client);
    }
}
