#pragma once

// 只負責輸出的簡單 JSON writer（規格第 7 節）。
// 字串以 UTF-8 輸出，跳脫 "、\ 與控制字元；浮點數以 std::to_chars 輸出，不受地區設定影響。

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace ape {

class JsonWriter {
public:
    // indent = 0 時輸出單行
    explicit JsonWriter(int indent = 2) : indent_(indent) {}

    JsonWriter& begin_object();
    JsonWriter& end_object();
    JsonWriter& begin_array();
    JsonWriter& end_array();
    JsonWriter& key(std::string_view name);

    JsonWriter& value(std::string_view text);
    JsonWriter& value(const char* text) { return value(std::string_view(text)); }
    JsonWriter& value(std::int64_t number);
    JsonWriter& value(int number) { return value(static_cast<std::int64_t>(number)); }
    JsonWriter& value(double number);
    JsonWriter& value(bool flag);
    JsonWriter& null();

    // 常用組合：key + value
    template <typename T>
    JsonWriter& field(std::string_view name, const T& v)
    {
        key(name);
        return value(v);
    }

    const std::string& str() const { return out_; }

private:
    struct Level {
        bool array = false;
        bool empty = true;
    };

    void before_value();
    void newline();
    void write_string(std::string_view text);

    std::string out_;
    std::vector<Level> stack_;
    int indent_ = 2;
    bool after_key_ = false;
};

} // namespace ape
