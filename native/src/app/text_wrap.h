// 0.126.0: word wrapping for the shell's text (ui/shell_widgets.cpp wrapText), split from it so the tests can run it with a width function of their own,
// and a small cache of wrapped text. The shell wraps the same captions every frame (255 Hz). Each wrap measures every partial line once (O(W^2) widths
// for W words). The cache gives the same lines for the same text, font, size and width.
#pragma once

#include <cstddef>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace app {

// s wrapped at spaces (and at '\n') so no line is wider than maxW by width(line). The rules of the shell since stage 5j: a lone "…" never stands on a
// line of its own, and a lone key ("R", "1", "+") never ends a line.
template <class Width>
std::vector<std::string> wrapWords(const std::string& s, float maxW, Width width) {
    std::vector<std::string> lines;
    std::size_t a = 0;
    while (a <= s.size()) {
        std::size_t nl = s.find('\n', a);
        if (nl == std::string::npos) nl = s.size();
        const std::string para = s.substr(a, nl - a);
        a = nl + 1;
        std::string cur;
        std::size_t p = 0;
        while (p <= para.size()) {
            std::size_t q = para.find(' ', p);
            if (q == std::string::npos) q = para.size();
            const std::string w = para.substr(p, q - p);
            p = q + 1;
            if (w.empty() && q != para.size()) continue;
            const std::string tryLine = cur.empty() ? w : cur + " " + w;
            if (!cur.empty() && width(tryLine) > maxW + 0.01f) {   // (0.39.2: + a hair for float rounding: a room made exactly as wide as the text, as the fact line does, wrapped its last word in some fonts)
                const std::size_t sp = cur.rfind(' ');
                if (w == "…" && sp != std::string::npos) { lines.push_back(cur.substr(0, sp)); cur = cur.substr(sp + 1) + " …"; }   // stage 5j looks: a lone "…" ("more decay modes") never stands on a line of its own: the word before it comes with it
                else {
                    // 0.39.3: a lone key ("R" of "R reset view", "1 2 3" of "1 2 3 switch lab", "+") never ends a line: it goes down with the words after it
                    const auto loneKey = [](const std::string& l, std::size_t at) { const char k = l[at + 1]; return l.size() == at + 2 && ((k >= 'A' && k <= 'Z') || (k >= '0' && k <= '9') || k == '+'); };
                    std::string head = cur, tail = w;
                    for (std::size_t at = head.rfind(' '); at != std::string::npos && loneKey(head, at); at = head.rfind(' ')) { tail = head.substr(at + 1) + " " + tail; head = head.substr(0, at); }
                    lines.push_back(head); cur = tail;
                }
            } else cur = tryLine;
        }
        lines.push_back(cur);
    }
    return lines;
}

// Wrapped lines by (style, font, size in pixels, width, text). style: the caller's text type and bold. font: the face (its pointer) and a number that changes
// when the fonts are loaded again. Bounded: emptied when it holds kMax texts.
class WrapCache {
public:
    static constexpr std::size_t kMax = 512;
    struct Key { int style = 0; const void* font = nullptr; long fontGen = 0; float px = 0, maxW = 0; };
    template <class Width>
    const std::vector<std::string>& get(const Key& k, const std::string& s, Width width) {
        std::string key(sizeof(int) + sizeof(const void*) + sizeof(long) + 2 * sizeof(float), '\0');
        char* o = &key[0];
        std::memcpy(o, &k.style, sizeof(int)); o += sizeof(int);
        std::memcpy(o, &k.font, sizeof(const void*)); o += sizeof(const void*);
        std::memcpy(o, &k.fontGen, sizeof(long)); o += sizeof(long);
        std::memcpy(o, &k.px, sizeof(float)); o += sizeof(float);
        std::memcpy(o, &k.maxW, sizeof(float));
        key += s;
        const auto it = map_.find(key);
        if (it != map_.end()) return it->second;
        if (map_.size() >= kMax) map_.clear();
        made_++;
        return map_.emplace(std::move(key), wrapWords(s, k.maxW, width)).first->second;
    }
    std::size_t size() const { return map_.size(); }
    long made() const { return made_; }                   // the wraps made (not found in the cache)
    void clear() { map_.clear(); }
private:
    std::unordered_map<std::string, std::vector<std::string>> map_;
    long made_ = 0;
};

}  // namespace app
