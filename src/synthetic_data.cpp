#include "synthetic_data.hpp"

#include <iomanip>
#include <random>
#include <sstream>

namespace demo {
namespace {

std::string numberedId(const std::string& prefix, int value) {
    std::ostringstream stream;
    stream << prefix << std::setw(3) << std::setfill('0') << value;
    return stream.str();
}

}  // 匿名命名空间结束

InspectionData SyntheticDataGenerator::generate(const Recipe& recipe) const {
    InspectionData data;
    data.seed = recipe.seed;
    data.simulation = {
        "检测数据 Payload",
        "使用固定 seed 的伪随机生成器，为每个区域创建 12 个仅含元数据的 Frame，并生成可复现的缺陷记录。",
        "真实 Detector 会传输经过标定的 Pixel Buffer，采集元数据、checksum 和算法结果需要保留完整 Lineage。",
        "未实现 Pixel、Sensor 噪声、光学模型、标定、配准、验证模型和 false-positive 统计。"
    };

    std::mt19937_64 random(recipe.seed);
    std::bernoulli_distribution hasDefect(recipe.defectProbability);
    std::uniform_int_distribution<int> coordinate(0, 1023);
    std::uniform_real_distribution<double> confidence(0.72, 0.995);
    std::uniform_real_distribution<double> sizeNm(8.0, 95.0);
    std::uniform_int_distribution<std::uint64_t> checksum;
    int defectSequence = 1;

    for (const auto& region : recipe.regions) {
        for (int frameSequence = 1; frameSequence <= 12; ++frameSequence) {
            FrameManifest frame{
                numberedId(region.id + "-F", frameSequence), region.id,
                frameSequence, 1024, 1024, checksum(random)};
            data.frames.push_back(frame);
            if (hasDefect(random)) {
                data.defects.push_back({
                    numberedId("D", defectSequence++), region.id, frame.frameId,
                    coordinate(random), coordinate(random), confidence(random), sizeNm(random)});
            }
        }
    }
    return data;
}

}  // demo 命名空间结束
