// Host-only GZDoom adapter. Write one JSONL record per non-abstract body
// after the engine finishes building it and before it releases the item list.
#ifndef CITROGX_DOOM_MANIFEST_HPP
#define CITROGX_DOOM_MANIFEST_HPP

#include <cstdio>

namespace citrogx::doom {

template <class Function>
bool writeFunction(std::FILE* out, const char* name, const Function& function) {
    if (!out || !name || !*name || !function.Code || function.CodeSize <= 0) {
        return false;
    }
    std::fputs("{\"name\":\"", out);
    for (const auto* p = reinterpret_cast<const unsigned char*>(name); *p; ++p) {
        if (*p < 32) {
            std::fprintf(out, "\\u%04x", unsigned(*p));
        } else {
            if (*p == '"' || *p == '\\') {
                std::fputc('\\', out);
            }
            std::fputc(*p, out);
        }
    }
    std::fprintf(out, "\",\"regs\":[%u,%u,%u,%u],\"args\":%u,\"maxparam\":%u,\"code\":[",
                 unsigned(function.NumRegD), unsigned(function.NumRegF), unsigned(function.NumRegS),
                 unsigned(function.NumRegA), unsigned(function.NumArgs), unsigned(function.MaxParam));
    for (int i = 0; i < function.CodeSize; ++i) {
        std::fprintf(out, "%s%u", i ? "," : "", unsigned(function.Code[i].word));
    }
    std::fputs("]}\n", out);
    return !std::ferror(out);
}

} // namespace citrogx::doom
#endif
