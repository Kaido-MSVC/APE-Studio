// 原型測試工具：
//   wavtool gen <out.wav> <seconds>   產生 44.1 kHz／16-bit／立體聲測試 WAV（正弦波＋決定性雜訊）
//   wavtool cmp <a.wav> <b.wav>       比對兩個 WAV 的 fmt 與 PCM 資料，一致回傳 0

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <numbers>
#include <optional>
#include <print>
#include <string>
#include <vector>

namespace {

struct Wav {
    std::vector<char> fmt;
    std::vector<char> data;
};

void put_u32(std::ofstream& out, std::uint32_t v) { out.write(reinterpret_cast<const char*>(&v), 4); }
void put_u16(std::ofstream& out, std::uint16_t v) { out.write(reinterpret_cast<const char*>(&v), 2); }

int generate(const char* path, int seconds)
{
    constexpr std::uint32_t rate = 44100;
    constexpr std::uint16_t channels = 2;
    constexpr std::uint16_t bits = 16;
    const std::uint32_t frames = rate * static_cast<std::uint32_t>(seconds);
    const std::uint32_t data_bytes = frames * channels * (bits / 8);

    std::ofstream out(path, std::ios::binary);
    if (!out)
        return 1;
    out.write("RIFF", 4);
    put_u32(out, 36 + data_bytes);
    out.write("WAVEfmt ", 8);
    put_u32(out, 16);
    put_u16(out, 1);
    put_u16(out, channels);
    put_u32(out, rate);
    put_u32(out, rate * channels * (bits / 8));
    put_u16(out, channels * (bits / 8));
    put_u16(out, bits);
    out.write("data", 4);
    put_u32(out, data_bytes);

    std::uint32_t lcg = 12345;
    for (std::uint32_t i = 0; i < frames; ++i) {
        const double t = static_cast<double>(i) / rate;
        for (int ch = 0; ch < channels; ++ch) {
            lcg = lcg * 1664525u + 1013904223u;
            const double noise = (static_cast<double>(lcg >> 16) / 65535.0 - 0.5) * 0.05;
            const double freq = ch == 0 ? 440.0 : 659.25;
            const double v = 0.6 * std::sin(2.0 * std::numbers::pi * freq * t) + noise;
            put_u16(out, static_cast<std::uint16_t>(static_cast<std::int16_t>(v * 32767.0)));
        }
    }
    return out ? 0 : 1;
}

std::optional<Wav> load(const char* path)
{
    std::ifstream in(path, std::ios::binary);
    std::vector<char> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (bytes.size() < 12 || std::memcmp(bytes.data(), "RIFF", 4) != 0 || std::memcmp(bytes.data() + 8, "WAVE", 4) != 0)
        return std::nullopt;
    Wav wav;
    size_t pos = 12;
    while (pos + 8 <= bytes.size()) {
        std::uint32_t size = 0;
        std::memcpy(&size, bytes.data() + pos + 4, 4);
        const size_t begin = pos + 8;
        const size_t end = std::min(bytes.size(), begin + size);
        if (std::memcmp(bytes.data() + pos, "fmt ", 4) == 0)
            wav.fmt.assign(bytes.begin() + static_cast<std::ptrdiff_t>(begin), bytes.begin() + static_cast<std::ptrdiff_t>(end));
        else if (std::memcmp(bytes.data() + pos, "data", 4) == 0)
            wav.data.assign(bytes.begin() + static_cast<std::ptrdiff_t>(begin), bytes.begin() + static_cast<std::ptrdiff_t>(end));
        pos = begin + size + (size & 1);
    }
    if (wav.fmt.empty() || wav.data.empty())
        return std::nullopt;
    return wav;
}

int compare(const char* a_path, const char* b_path)
{
    const auto a = load(a_path);
    const auto b = load(b_path);
    if (!a || !b) {
        std::println(stderr, "無法解析 WAV：{}", !a ? a_path : b_path);
        return 2;
    }
    if (a->fmt != b->fmt) {
        std::println("fmt 不一致");
        return 1;
    }
    if (a->data != b->data) {
        std::println("PCM 不一致（{} vs {} 位元組）", a->data.size(), b->data.size());
        return 1;
    }
    std::println("PCM 一致：{} 位元組", a->data.size());
    return 0;
}

} // namespace

int main(int argc, char** argv)
{
    const std::string cmd = argc > 1 ? argv[1] : "";
    if (cmd == "gen" && argc == 4)
        return generate(argv[2], std::stoi(argv[3]));
    if (cmd == "cmp" && argc == 4)
        return compare(argv[2], argv[3]);
    std::println(stderr, "用法：wavtool gen <out.wav> <seconds> | wavtool cmp <a.wav> <b.wav>");
    return 2;
}
