// 測試工具：
//   wavtool gen <out> <seconds> [--rate N] [--bits 8|16|24|32] [--channels N] [--float] [--aiff]
//       產生測試音訊（正弦波＋決定性雜訊）。預設 44.1 kHz／16-bit／立體聲 WAV。
//       --float 產生 32-bit IEEE 浮點 WAV；--aiff 產生 AIFF（大端序）。
//   wavtool cmp <a.wav> <b.wav>
//       比對兩個 WAV 的 fmt 與 PCM 資料，一致回傳 0
//   wavtool corrupt <file> <offset> <count>
//       把檔案從 offset 起的 count 個位元組反轉（XOR 0xFF），用於損毀檔測試

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <numbers>
#include <optional>
#include <print>
#include <string>
#include <string_view>
#include <vector>

namespace {

struct Wav {
    std::vector<char> fmt;
    std::vector<char> data;
};

struct GenOptions {
    std::uint32_t rate = 44100;
    std::uint16_t bits = 16;
    std::uint16_t channels = 2;
    bool floating = false;
    bool aiff = false;
};

class Writer {
public:
    explicit Writer(bool big_endian) : big_endian_(big_endian) {}

    void bytes(std::string_view text) { buffer_.insert(buffer_.end(), text.begin(), text.end()); }
    void uint(std::uint64_t v, int size)
    {
        for (int i = 0; i < size; ++i) {
            const int shift = big_endian_ ? (size - 1 - i) * 8 : i * 8;
            buffer_.push_back(static_cast<char>((v >> shift) & 0xFF));
        }
    }
    std::vector<char>& buffer() { return buffer_; }

private:
    bool big_endian_;
    std::vector<char> buffer_;
};

// AIFF 的取樣率以 80-bit IEEE 754 extended 表示
void write_extended(Writer& w, double value)
{
    int exponent = 0;
    const double mantissa = std::frexp(value, &exponent);  // value = mantissa * 2^exponent, 0.5 <= m < 1
    const auto bits = static_cast<std::uint64_t>(std::ldexp(mantissa, 64));
    w.uint(static_cast<std::uint64_t>(exponent - 1 + 16383), 2);
    w.uint(bits, 8);
}

int generate(const std::filesystem::path& path, int seconds, const GenOptions& o)
{
    const std::uint32_t frames = o.rate * static_cast<std::uint32_t>(seconds);
    const std::uint32_t bytes_per_sample = o.bits / 8u;
    const std::uint32_t data_bytes = frames * o.channels * bytes_per_sample;

    Writer w(o.aiff);
    if (o.aiff) {
        w.bytes("FORM");
        w.uint(4 + 26 + 16 + data_bytes, 4);
        w.bytes("AIFFCOMM");
        w.uint(18, 4);
        w.uint(o.channels, 2);
        w.uint(frames, 4);
        w.uint(o.bits, 2);
        write_extended(w, o.rate);
        w.bytes("SSND");
        w.uint(8 + data_bytes, 4);
        w.uint(0, 4);  // offset
        w.uint(0, 4);  // block size
    } else {
        w.bytes("RIFF");
        w.uint(36 + data_bytes, 4);
        w.bytes("WAVEfmt ");
        w.uint(16, 4);
        w.uint(o.floating ? 3 : 1, 2);
        w.uint(o.channels, 2);
        w.uint(o.rate, 4);
        w.uint(o.rate * o.channels * bytes_per_sample, 4);
        w.uint(o.channels * bytes_per_sample, 2);
        w.uint(o.bits, 2);
        w.bytes("data");
        w.uint(data_bytes, 4);
    }

    std::uint32_t lcg = 12345;
    for (std::uint32_t i = 0; i < frames; ++i) {
        const double t = static_cast<double>(i) / o.rate;
        for (int ch = 0; ch < o.channels; ++ch) {
            lcg = lcg * 1664525u + 1013904223u;
            const double noise = (static_cast<double>(lcg >> 16) / 65535.0 - 0.5) * 0.05;
            const double freq = 220.0 * (1.0 + 0.5 * ch);
            const double v = 0.6 * std::sin(2.0 * std::numbers::pi * freq * t) + noise;
            if (o.floating) {
                const float f = static_cast<float>(v);
                std::uint32_t raw = 0;
                std::memcpy(&raw, &f, 4);
                w.uint(raw, 4);
            } else if (o.bits == 8) {
                // WAV 的 8-bit 為無號數，AIFF 為有號數
                const auto s = static_cast<std::int8_t>(v * 127.0);
                w.uint(o.aiff ? static_cast<std::uint8_t>(s) : static_cast<std::uint8_t>(s + 128), 1);
            } else {
                const double scale = std::ldexp(1.0, o.bits - 1) - 1.0;
                const auto s = static_cast<std::int64_t>(v * scale);
                w.uint(static_cast<std::uint64_t>(s), static_cast<int>(bytes_per_sample));
            }
        }
    }

    std::ofstream out(path, std::ios::binary);
    out.write(w.buffer().data(), static_cast<std::streamsize>(w.buffer().size()));
    return out ? 0 : 1;
}

std::optional<Wav> load(const std::filesystem::path& path)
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

int compare(const std::filesystem::path& a_path, const std::filesystem::path& b_path)
{
    const auto a = load(a_path);
    const auto b = load(b_path);
    if (!a || !b) {
        std::println(stderr, "無法解析 WAV：{}", (!a ? a_path : b_path).string());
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

int corrupt(const std::filesystem::path& path, long long offset, int count)
{
    std::fstream file(path, std::ios::binary | std::ios::in | std::ios::out);
    if (!file)
        return 1;
    for (int i = 0; i < count; ++i) {
        file.seekg(offset + i);
        const int c = file.get();
        if (c == EOF)
            return 1;
        file.seekp(offset + i);
        file.put(static_cast<char>(c ^ 0xFF));
    }
    return file ? 0 : 1;
}

} // namespace

int wmain(int argc, wchar_t** argv)
{
    // 路徑可能含中文，一律用寬字元參數
    const std::wstring cmd = argc > 1 ? argv[1] : L"";
    if (cmd == L"gen" && argc >= 4) {
        GenOptions o;
        for (int i = 4; i < argc; ++i) {
            const std::wstring_view arg = argv[i];
            if (arg == L"--float") {
                o.floating = true;
                o.bits = 32;
            } else if (arg == L"--aiff") {
                o.aiff = true;
            } else if (i + 1 < argc && arg == L"--rate") {
                o.rate = static_cast<std::uint32_t>(std::stoul(argv[++i]));
            } else if (i + 1 < argc && arg == L"--bits") {
                o.bits = static_cast<std::uint16_t>(std::stoi(argv[++i]));
            } else if (i + 1 < argc && arg == L"--channels") {
                o.channels = static_cast<std::uint16_t>(std::stoi(argv[++i]));
            } else {
                std::println(stderr, "未知的選項");
                return 2;
            }
        }
        if (o.bits != 8 && o.bits != 16 && o.bits != 24 && o.bits != 32) {
            std::println(stderr, "--bits 只支援 8、16、24、32");
            return 2;
        }
        return generate(argv[2], std::stoi(argv[3]), o);
    }
    if (cmd == L"cmp" && argc == 4)
        return compare(argv[2], argv[3]);
    if (cmd == L"corrupt" && argc == 5)
        return corrupt(argv[2], std::stoll(argv[3]), std::stoi(argv[4]));
    std::println(stderr, "用法：wavtool gen <out> <seconds> [選項] | cmp <a.wav> <b.wav> | corrupt <file> <offset> <count>");
    return 2;
}
