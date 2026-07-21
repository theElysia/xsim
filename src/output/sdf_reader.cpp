/**
 * @file sdf_reader.cpp
 * @brief SDF 解析器实现 (minimal subset)
 */
#include "output/sdf_reader.h"
#include "prim/prim_logic.h"
#include "logger.h"

#include <fstream>
#include <sstream>
#include <cstdlib>

namespace xsim {

// ============================================================================
// Tokenizer
// ============================================================================

struct SdfTokens {
    ZVector<ZString> tokens;
    usize pos = 0;

    bool has_next() const { return pos < tokens.size(); }
    const ZString &peek() const { return tokens[pos]; }
    const ZString &next() { return tokens[pos++]; }

    void expect(const ZString &s) {
        if (pos >= tokens.size() || tokens[pos] != s) {
            ZLOG_RAW("    [sdf] expected '{}' got '{}'", s,
                     pos < tokens.size() ? tokens[pos] : "<eof>");
        } else {
            pos++;
        }
    }
};

static SdfTokens tokenize(const ZString &content) {
    SdfTokens result;
    ZString tok;
    for (usize i = 0; i < content.size(); ++i) {
        char c = content[i];
        if (c == '(' || c == ')') {
            if (!tok.empty()) { result.tokens.push_back(tok); tok.clear(); }
            result.tokens.push_back(ZString(1, c));
        } else if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
            if (!tok.empty()) { result.tokens.push_back(tok); tok.clear(); }
        } else if (c == '"') {
            // Quoted string
            ++i;
            while (i < content.size() && content[i] != '"')
                tok += content[i++];
            result.tokens.push_back(tok); tok.clear();
        } else {
            tok += c;
        }
    }
    if (!tok.empty()) result.tokens.push_back(tok);
    return result;
}

// ============================================================================
// Parser
// ============================================================================

static void skip_sexpr(SdfTokens &t) {
    if (!t.has_next()) return;
    if (t.peek() == "(") {
        t.next(); // skip '('
        int depth = 1;
        while (t.has_next() && depth > 0) {
            if (t.peek() == "(") depth++;
            else if (t.peek() == ")") depth--;
            t.next();
        }
    } else {
        t.next();
    }
}

/// Parse a delay value like "5.0" or "(5.0)" or "(5.0:6.0:7.0)" → typ value
static Time parse_delay_value(SdfTokens &t) {
    if (!t.has_next()) return 0;

    if (t.peek() == "(") {
        t.next(); // skip '('
        if (!t.has_next()) return 0;
        // Collect all values until ')'
        ZVector<ZString> vals;
        while (t.has_next() && t.peek() != ")")
            vals.push_back(t.next());
        if (t.has_next()) t.next(); // skip ')'
        if (vals.empty()) return 0;
        // 1 value: min=typ=max; 2 values: min=typ, max; 3 values: min, typ, max
        usize typ_idx = (vals.size() >= 3) ? 1 : 0;
        return static_cast<Time>(std::atof(vals[typ_idx].c_str()));
    } else {
        return static_cast<Time>(std::atof(t.next().c_str()));
    }
}

ZVector<SdfIopath> SdfReader::parse(const ZString &path) {
    ZVector<SdfIopath> result;

    std::ifstream file(path);
    if (!file.is_open()) {
        ZLOG_RAW("    [sdf] cannot open {}", path);
        return result;
    }

    ZString content((std::istreambuf_iterator<char>(file)),
                     std::istreambuf_iterator<char>());
    auto t = tokenize(content);

    ZString cur_instance;
    while (t.has_next()) {
        ZString tok = t.next();

        if (tok == "(" && t.has_next() && t.peek() == "INSTANCE") {
            t.next(); // skip INSTANCE
            if (t.has_next()) cur_instance = t.next();
            if (t.has_next() && t.peek() == ")") t.next(); // optional ')'

        } else if (tok == "(" && t.has_next() && t.peek() == "IOPATH") {
            t.next(); // skip IOPATH
            if (!t.has_next()) break;
            ZString in = t.next();
            if (!t.has_next()) break;
            ZString out = t.next();

            // Read rise delay (could be Min:Typ:Max triplet)
            Time rise = parse_delay_value(t);

            // Read fall delay (could be Min:Typ:Max triplet, or absent)
            Time fall = rise;
            if (t.has_next() && t.peek() != ")") {
                fall = parse_delay_value(t);
            }

            if (!cur_instance.empty()) {
                result.push_back({cur_instance, in, out, rise, fall});
                ZLOG_RAW("    [sdf] IOPATH {}/{} -> {}  rise={} fall={}",
                         cur_instance, in, out, rise, fall);
            }

        } else if (tok == "(") {
            skip_sexpr(t); // skip unknown sexpr
        }
    }

    ZLOG_RAW("    [sdf] {} IOPATHs parsed", result.size());
    return result;
}

// ============================================================================
// Annotation
// ============================================================================

int SdfReader::annotate(Module &top, const ZVector<SdfIopath> &iopaths) {
    int count = 0;
    for (auto &io : iopaths) {
        // 在子模块中查找匹配实例
        for (auto &sub : top.submodules()) {
            if (sub->name() != io.instance) continue;

            Node *in_node = sub->find_node(io.in_port);
            Node *out_node = sub->find_node(io.out_port);
            if (!in_node || !out_node) continue;

            // 找到驱动 out_node 的 Buf, 设置 SDF 延迟
            for (auto *drv : out_node->drivers()) {
                auto *buf = dynamic_cast<PrimBuf *>(drv);
                if (buf) {
                    PrimDelay pd;
                    pd.rise = io.rise;
                    pd.fall = io.fall;
                    pd.turn_off = (io.rise < io.fall) ? io.rise : io.fall;
                    buf->set_delay(pd);
                    count++;
                    break;
                }
            }
        }
    }
    ZLOG_RAW("    [sdf] {} delays annotated", count);
    return count;
}

} // namespace xsim
