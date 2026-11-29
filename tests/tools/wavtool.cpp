// 測試工具：
//   wavtool gen <out> <seconds> [--rate N] [--bits 8|16|24|32] [--channels N] [--float] [--aiff|--w64|--rf64]
//       產生測試音訊（正弦波＋決定性雜訊）。預設 44.1 kHz／16-bit／立體聲 WAV。
//       --float 產生 32-bit IEEE 浮點；--aiff 產生 AIFF（大端序）；
//       --w64 產生 Sony Wave64；--rf64 產生 RF64（EBU Tech 3306，含 ds64 區塊）。
//   wavtool cmp <a.wav> <b.wav>
//       比對兩個 WAV 的 fmt 與 PCM 資料，一致回傳 0
//   wavtool corrupt <file> <offset> <count>
//       把檔案從 offset 起的 count 個位元組反轉（XOR 0xFF），用於損毀檔測試
//   wavtool append-chunk <file> <id> <data-file>
//       在 WAV（RIFF）或 AIFF（FORM）檔尾加上一個區塊（id 為 4 個字元，例如 "id3 "、"LIST"），
//       並更新檔頭大小；用於標籤轉換測試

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
    enum class Container { wav, aiff, w64, rf64 } container = Container::wav;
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

// W64 的 GUID：前 8 位元組為小端序欄位，其餘照順序
void write_w64_guid(Writer& w, std::string_view fourcc, std::uint16_t d2, std::uint16_t d3,
                    const unsigned char (&tail)[8])
{
    w.bytes(fourcc);
    w.uint(d2, 2);
    w.uint(d3, 2);
    for (const unsigned char c : tail)
        w.uint(c, 1);
}

constexpr unsigned char kW64RiffTail[8] = {0xA5, 0xD6, 0x28, 0xDB, 0x04, 0xC1, 0x00, 0x00};
constexpr unsigned char kW64ChunkTail[8] = {0x8C, 0xD1, 0x00, 0xC0, 0x4F, 0x8E, 0xDB, 0x8A};

void write_fmt_body(Writer& w, const GenOptions& o, std::uint32_t bytes_per_sample)
{
    w.uint(o.floating ? 3 : 1, 2);
    w.uint(o.channels, 2);
    w.uint(o.rate, 4);
    w.uint(o.rate * o.channels * bytes_per_sample, 4);
    w.uint(o.channels * bytes_per_sample, 2);
    w.uint(o.bits, 2);
}

int generate(const std::filesystem::path& path, int seconds, const GenOptions& o)
{
    using C = GenOptions::Container;
    const std::uint32_t frames = o.rate * static_cast<std::uint32_t>(seconds);
    const std::uint32_t bytes_per_sample = o.bits / 8u;
    const std::uint32_t data_bytes = frames * o.channels * bytes_per_sample;
    const std::uint64_t w64_pad = (8 - data_bytes % 8) % 8;

    Writer w(o.container == C::aiff);
    if (o.container == C::w64) {
        // riff(16+8) + wave(16) + fmt (24+16) + data(24+N) + 補齊 8 位元組
        const std::uint64_t total = 24 + 16 + 40 + 24 + data_bytes + w64_pad;
        write_w64_guid(w, "riff", 0x912E, 0x11CF, kW64RiffTail);
        w.uint(total, 8);
        write_w64_guid(w, "wave", 0xACF3, 0x11D3, kW64ChunkTail);
        write_w64_guid(w, "fmt ", 0xACF3, 0x11D3, kW64ChunkTail);
        w.uint(24 + 16, 8);
        write_fmt_body(w, o, bytes_per_sample);
        write_w64_guid(w, "data", 0xACF3, 0x11D3, kW64ChunkTail);
        w.uint(24 + static_cast<std::uint64_t>(data_bytes), 8);
    } else if (o.container == C::rf64) {
        // RF64：RIFF 與 data 的 32-bit 大小填 0xFFFFFFFF，實際大小放在 ds64
        const std::uint64_t riff_size = 4 + (8 + 28) + (8 + 16) + 8 + static_cast<std::uint64_t>(data_bytes);
        w.bytes("RF64");
        w.uint(0xFFFFFFFF, 4);
        w.bytes("WAVEds64");
        w.uint(28, 4);
        w.uint(riff_size, 8);
        w.uint(data_bytes, 8);
        w.uint(frames, 8);
        w.uint(0, 4);  // table length
        w.bytes("fmt ");
        w.uint(16, 4);
        write_fmt_body(w, o, bytes_per_sample);
        w.bytes("data");
        w.uint(0xFFFFFFFF, 4);
    } else if (o.container == C::aiff) {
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
        write_fmt_body(w, o, bytes_per_sample);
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
                w.uint(o.container == C::aiff ? static_cast<std::uint8_t>(s) : static_cast<std::uint8_t>(s + 128), 1);
            } else {
                const double scale = std::ldexp(1.0, o.bits - 1) - 1.0;
                const auto s = static_cast<std::int64_t>(v * scale);
                w.uint(static_cast<std::uint64_t>(s), static_cast<int>(bytes_per_sample));
            }
        }
    }

    if (o.container == C::w64) {
        for (std::uint64_t i = 0; i < w64_pad; ++i)
            w.uint(0, 1);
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

int append_chunk(const std::filesystem::path& path, std::wstring_view id, const std::filesystem::path& data_path)
{
    if (id.size() != 4)
        return 2;
    std::ifstream data_in(data_path, std::ios::binary);
    const std::vector<char> data((std::istreambuf_iterator<char>(data_in)), std::istreambuf_iterator<char>());
    std::fstream file(path, std::ios::binary | std::ios::in | std::ios::out);
    if (!file || !std::filesystem::exists(data_path) || data_in.bad())
        return 1;
    char header[12];
    file.read(header, sizeof header);
    const bool riff = std::memcmp(header, "RIFF", 4) == 0;
    const bool aiff = std::memcmp(header, "FORM", 4) == 0;
    if (!riff && !aiff)
        return 1;
    auto put32 = [&](std::uint32_t v) {
        char b[4];
        for (int i = 0; i < 4; ++i)
            b[i] = static_cast<char>(riff ? (v >> (8 * i)) & 0xFF : (v >> (8 * (3 - i))) & 0xFF);
        file.write(b, 4);
    };
    file.seekp(0, std::ios::end);
    for (const wchar_t c : id)
        file.put(static_cast<char>(c));
    put32(static_cast<std::uint32_t>(data.size()));
    file.write(data.data(), static_cast<std::streamsize>(data.size()));
    if (data.size() & 1)
        file.put(char{});
    const auto total = static_cast<std::uint32_t>(file.tellp());
    file.seekp(4);
    put32(total - 8);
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
                o.container = GenOptions::Container::aiff;
            } else if (arg == L"--w64") {
                o.container = GenOptions::Container::w64;
            } else if (arg == L"--rf64") {
                o.container = GenOptions::Container::rf64;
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
    if (cmd == L"append-chunk" && argc == 5)
        return append_chunk(argv[2], argv[3], argv[4]);
    if (cmd == L"corrupt" && argc == 5)
        return corrupt(argv[2], std::stoll(argv[3]), std::stoi(argv[4]));
    std::println(stderr, "用法：wavtool gen <out> <seconds> [選項] | cmp <a.wav> <b.wav> | corrupt <file> <offset> <count>");
    return 2;
}
