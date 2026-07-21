/**
 * @file prim_display.cpp
 * @brief PrimDisplay 实现 — 格式解析 + 运行时输出
 */
#include "prim/prim_display.h"

#include <cstdio>

namespace xsim {

// ---- Serialization ----
void PrimDisplay::serialize_extra(ZVector<u8> &out) const {
    u16 len = static_cast<u16>(format_.size());
    out.insert(out.end(), reinterpret_cast<const u8 *>(&len),
               reinterpret_cast<const u8 *>(&len) + 2);
    out.insert(out.end(), reinterpret_cast<const u8 *>(format_.data()),
               reinterpret_cast<const u8 *>(format_.data()) + len);
    out.push_back(newline_ ? 1 : 0);
    out.push_back(fired_ ? 1 : 0);
}
void PrimDisplay::deserialize_extra(const u8 *&data, u32 &remaining) {
    u16 len = *reinterpret_cast<const u16 *>(data); data += 2; remaining -= 2;
    format_.assign(reinterpret_cast<const char *>(data), len);
    data += len; remaining -= len;
    newline_ = (data[0] != 0); data += 1; remaining -= 1;
    fired_ = (data[0] != 0); data += 1; remaining -= 1;
}
// ----

/// @brief 将格式字符串 + 参数值展开为最终输出字符串
ZString format_display(const ZString &fmt, const ZVector<Node *> &args) {
    ZString result;
    usize arg_idx = 0;

    for (usize i = 0; i < fmt.size(); ++i) {
        if (fmt[i] == '%' && i + 1 < fmt.size()) {
            // 跳过宽度/填充数字前缀 (如 %0d, %8b)
            usize spec_pos = i + 1;
            while (spec_pos < fmt.size() && fmt[spec_pos] >= '0' && fmt[spec_pos] <= '9')
                spec_pos++;
            if (spec_pos >= fmt.size()) { result += fmt[i]; break; }
            char spec = fmt[spec_pos];
            i = spec_pos;  // 指向格式符字符

            if (arg_idx >= args.size()) {
                result += fmt[i]; // 参数不足, 原样输出
                continue;
            }

            const SimValue &v = args[arg_idx]->value();
            u64 val = v.word_val(0);
            bool is_x = (v.word_valX(0) != 0);
            arg_idx++;

            if (is_x) {
                result += 'x';
                continue;
            }

            switch (spec) {
            case 'd': case 'D':
                result += std::to_string(val);
                break;
            case 'b': case 'B': {
                u32 w = args[arg_idx - 1]->width();
                if (w > 64) w = 64;
                for (u32 j = w; j > 0; --j)
                    result += ((val >> (j - 1)) & 1) ? '1' : '0';
                break;
            }
            case 'h': case 'H':
            case 'x': case 'X': {
                char buf[32];
                std::snprintf(buf, sizeof(buf), "%llx", (unsigned long long)val);
                result += buf;
                break;
            }
            case 'c': case 'C':
                result += static_cast<char>(val & 0xFF);
                break;
            default:
                result += '%';
                result += spec;
                break;
            }
        } else {
            result += fmt[i];
        }
    }
    return result;
}

SimValue PrimDisplay::compute_output() {
    if (fired_) return SimValue(1);
    fired_ = true;
    ZString text = format_display(format_, inputs_);
    if (newline_)
        std::printf("%s\n", text.c_str());
    else
        std::printf("%s", text.c_str());
    std::fflush(stdout);
    return SimValue(1);
}

} // namespace xsim
