#pragma once

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <deque>
#include <fstream>
#include <random>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace nuonuo {

enum class QuoteCategory {
    Any = 0,
    Grandpa,
    Run,
    Sleep,
    Pet,
    Grab,
    Beg,
    BegIgnored,
    BegRewarded,
    WallKick,
    TieBring,
    TieReturn,
    TieSoloStart,
    TieStalk,
    TieBite,
    FeederDispense,
    FeederEat,
    Count
};

class QuoteBank {
public:
    QuoteBank() {
        LoadDefaults();
    }

    // Load quotes from UTF-8 text file (supports full Unicode / Chinese Windows paths!).
    // Returns total loaded count (>0 if file had valid quotes).
    size_t LoadFromUtf8File(const std::string& utf8_path) {
#ifdef _WIN32
        if (utf8_path.empty()) return 0;
        int wlen = MultiByteToWideChar(
            CP_UTF8, 0, utf8_path.data(), static_cast<int>(utf8_path.size()), nullptr, 0);
        if (wlen > 0) {
            std::wstring wpath(static_cast<size_t>(wlen), L'\0');
            MultiByteToWideChar(
                CP_UTF8, 0, utf8_path.data(), static_cast<int>(utf8_path.size()), &wpath[0], wlen);
            size_t n = LoadFromWideFile(wpath);
            if (n > 0) return n;
        }
#endif
        std::ifstream ifs(utf8_path, std::ios::binary);
        if (!ifs.is_open()) {
            return 0;
        }
        std::string content((std::istreambuf_iterator<char>(ifs)),
                            std::istreambuf_iterator<char>());
        return LoadFromUtf8String(content);
    }

#ifdef _WIN32
    // Native Win32 wide-path loader — guaranteed to open paths with Chinese/Unicode folder names!
    size_t LoadFromWideFile(const std::wstring& wide_path) {
        if (wide_path.empty()) return 0;
        HANDLE fh = CreateFileW(
            wide_path.c_str(),
            GENERIC_READ,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            nullptr,
            OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL,
            nullptr);
        if (fh == INVALID_HANDLE_VALUE) {
            return 0;
        }
        LARGE_INTEGER fsz = {};
        std::string content;
        if (GetFileSizeEx(fh, &fsz) && fsz.QuadPart > 0 && fsz.QuadPart < 16LL * 1024 * 1024) {
            content.resize(static_cast<size_t>(fsz.QuadPart));
            DWORD total_read = 0;
            while (total_read < static_cast<DWORD>(content.size())) {
                DWORD chunk = 0;
                if (!ReadFile(fh, &content[total_read],
                              static_cast<DWORD>(content.size()) - total_read, &chunk, nullptr) || chunk == 0) {
                    break;
                }
                total_read += chunk;
            }
            content.resize(total_read);
        }
        CloseHandle(fh);
        if (content.empty()) return 0;
        return LoadFromUtf8String(content);
    }
#endif

    size_t LoadFromUtf8String(const std::string& content) {
        std::vector<std::string> next_buckets[static_cast<size_t>(QuoteCategory::Count)];

        // Strip UTF-8 BOM if present
        size_t pos = 0;
        if (content.size() >= 3 &&
            static_cast<unsigned char>(content[0]) == 0xEF &&
            static_cast<unsigned char>(content[1]) == 0xBB &&
            static_cast<unsigned char>(content[2]) == 0xBF) {
            pos = 3;
        }

        size_t loaded = 0;
        while (pos < content.size()) {
            size_t eol = content.find('\n', pos);
            std::string line = (eol == std::string::npos)
                ? content.substr(pos)
                : content.substr(pos, eol - pos);
            pos = (eol == std::string::npos) ? content.size() : eol + 1;

            // Trim whitespace / CR
            TrimInPlace(line);
            if (line.empty() || line[0] == '#') {
                continue;
            }

            QuoteCategory cat = QuoteCategory::Any;
            if (line.front() == '[') {
                size_t close = line.find(']');
                if (close != std::string::npos && close > 1) {
                    std::string tag = line.substr(1, close - 1);
                    std::string rest = line.substr(close + 1);
                    TrimInPlace(rest);
                    if (!rest.empty()) {
                        cat = ParseTag(tag);
                        line = rest;
                    }
                }
            }

            next_buckets[static_cast<size_t>(cat)].push_back(line);
            ++loaded;
        }

        if (loaded == 0) {
            return 0;
        }

        for (size_t i = 0; i < static_cast<size_t>(QuoteCategory::Count); ++i) {
            buckets_[i] = std::move(next_buckets[i]);
            order_[i].clear();
            cursor_[i] = 0;
        }
        recent_history_.clear();

        // Ensure Any bucket always has fallback content
        if (buckets_[static_cast<size_t>(QuoteCategory::Any)].empty()) {
            buckets_[static_cast<size_t>(QuoteCategory::Any)].push_back(
                "喵。（本猫语录库被清空了，但我依然很抽象）");
        }
        return loaded;
    }

    size_t TotalCount() const {
        size_t sum = 0;
        for (size_t i = 0; i < static_cast<size_t>(QuoteCategory::Count); ++i) {
            sum += buckets_[i].size();
        }
        return sum;
    }

    // Pick a genuinely varied quote preferring the requested category while mixing in the
    // broad Any pool and enforcing global recent-history deduplication across ALL buckets!
    std::string Pick(QuoteCategory preferred, std::mt19937& rng, double any_mix_prob = 0.40) {
        size_t idx = static_cast<size_t>(preferred);
        size_t any_idx = static_cast<size_t>(QuoteCategory::Any);

        bool use_preferred = (preferred != QuoteCategory::Any) && !buckets_[idx].empty();
        if (use_preferred && any_mix_prob > 0.0 && !buckets_[any_idx].empty()) {
            std::uniform_real_distribution<double> u(0.0, 1.0);
            if (u(rng) < any_mix_prob) {
                use_preferred = false;
            }
        }

        size_t primary = use_preferred ? idx : any_idx;
        size_t fallback = (primary == any_idx) ? idx : any_idx;

        if (buckets_[primary].empty() && buckets_[fallback].empty()) {
            return "喵？";
        }

        std::string picked;
        if (!buckets_[primary].empty() && TryPopFreshFromBag(primary, rng, picked)) {
            RecordHistory(picked);
            return picked;
        }
        // If every line in the small preferred bucket was spoken recently, pull a fresh quote from Any!
        if (fallback != primary && !buckets_[fallback].empty() && TryPopFreshFromBag(fallback, rng, picked)) {
            RecordHistory(picked);
            return picked;
        }
        // Final fallback if global pool is tiny: pop normally from primary (avoiding immediate repeat).
        size_t final_b = !buckets_[primary].empty() ? primary : fallback;
        picked = PopFromBag(final_b, rng);
        RecordHistory(picked);
        return picked;
    }

private:
    std::vector<std::string> buckets_[static_cast<size_t>(QuoteCategory::Count)];
    std::vector<size_t> order_[static_cast<size_t>(QuoteCategory::Count)];
    size_t cursor_[static_cast<size_t>(QuoteCategory::Count)] = {};
    std::deque<std::string> recent_history_;

    bool IsRecent(const std::string& text) const {
        return std::find(recent_history_.begin(), recent_history_.end(), text) != recent_history_.end();
    }

    void RecordHistory(const std::string& text) {
        size_t total = TotalCount();
        size_t max_hist = std::min<size_t>(32, total > 2 ? (total * 2) / 3 : 1);
        if (max_hist == 0) return;
        recent_history_.push_back(text);
        while (recent_history_.size() > max_hist) {
            recent_history_.pop_front();
        }
    }

    bool TryPopFreshFromBag(size_t b, std::mt19937& rng, std::string& out) {
        auto& items = buckets_[b];
        if (items.empty()) return false;
        // Quick check whether this bucket has ANY non-recent line
        bool has_fresh = false;
        for (const auto& s : items) {
            if (!IsRecent(s)) {
                has_fresh = true;
                break;
            }
        }
        if (!has_fresh) return false;

        // Draw from shuffle bag (at most 2 passes) until we hit a non-recent line
        for (size_t attempt = 0; attempt < items.size() * 2; ++attempt) {
            std::string cand = PopFromBag(b, rng);
            if (!IsRecent(cand)) {
                out = std::move(cand);
                return true;
            }
        }
        return false;
    }

    static void TrimInPlace(std::string& s) {
        auto is_space = [](unsigned char c) {
            return c == ' ' || c == '\t' || c == '\r' || c == '\n';
        };
        while (!s.empty() && is_space(static_cast<unsigned char>(s.front()))) {
            s.erase(s.begin());
        }
        while (!s.empty() && is_space(static_cast<unsigned char>(s.back()))) {
            s.pop_back();
        }
    }

    static QuoteCategory ParseTag(std::string tag) {
        std::transform(tag.begin(), tag.end(), tag.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });
        if (tag == "grandpa") return QuoteCategory::Grandpa;
        if (tag == "run") return QuoteCategory::Run;
        if (tag == "sleep") return QuoteCategory::Sleep;
        if (tag == "pet") return QuoteCategory::Pet;
        if (tag == "grab") return QuoteCategory::Grab;
        if (tag == "beg") return QuoteCategory::Beg;
        if (tag == "beg_ignored") return QuoteCategory::BegIgnored;
        if (tag == "beg_rewarded") return QuoteCategory::BegRewarded;
        if (tag == "wall_kick") return QuoteCategory::WallKick;
        if (tag == "tie_bring") return QuoteCategory::TieBring;
        if (tag == "tie_return") return QuoteCategory::TieReturn;
        if (tag == "tie_solo_start") return QuoteCategory::TieSoloStart;
        if (tag == "tie_stalk") return QuoteCategory::TieStalk;
        if (tag == "tie_bite") return QuoteCategory::TieBite;
        if (tag == "feeder_dispense") return QuoteCategory::FeederDispense;
        if (tag == "feeder_eat") return QuoteCategory::FeederEat;
        return QuoteCategory::Any;
    }

    std::string PopFromBag(size_t b, std::mt19937& rng) {
        auto& items = buckets_[b];
        auto& bag = order_[b];
        if (bag.size() != items.size() || cursor_[b] >= bag.size()) {
            size_t last_item = (!bag.empty() && cursor_[b] > 0) ? bag[cursor_[b] - 1] : static_cast<size_t>(-1);
            bag.resize(items.size());
            for (size_t i = 0; i < items.size(); ++i) bag[i] = i;
            std::shuffle(bag.begin(), bag.end(), rng);
            // Avoid immediate duplicate across shuffle boundary
            if (bag.size() > 1 && bag[0] == last_item) {
                std::swap(bag[0], bag[bag.size() - 1]);
            }
            cursor_[b] = 0;
        }
        return items[bag[cursor_[b]++]];
    }

    void LoadDefaults() {
        buckets_[static_cast<size_t>(QuoteCategory::Any)] = {
            "其实我是外星派来监视你摸鱼的，目前进度：100%。",
            "大脑内存已满（总共1KB，其中999B装着干饭）。",
            "虽然我鼻梁上有点小灰毛，但不影响我是一只高贵的抽象猫。",
            "不要迷恋我，我只是一只几乎不占CPU的桌面传说。"
        };
        buckets_[static_cast<size_t>(QuoteCategory::Grandpa)] = {
            "低头看了一眼肚皮，这辈子也就这样了。",
            "思考猫生中，勿扰，除非现在开罐头。"
        };
        buckets_[static_cast<size_t>(QuoteCategory::Run)] = {
            "别问我去哪，连我自己都不知道下一步往哪拐！",
            "3、2、1，无理由加速！糯糯冲了！"
        };
        buckets_[static_cast<size_t>(QuoteCategory::Sleep)] = {
            "本猫已进入省电模式，CPU占用比你的大脑还低。"
        };
        buckets_[static_cast<size_t>(QuoteCategory::Pet)] = {
            "别rua了，脸都要被你摊成糯米饼了……好吧再rua一下。"
        };
        buckets_[static_cast<size_t>(QuoteCategory::Grab)] = {
            "放肆！你这是在拷打一只无辜的儒雅随和银点！"
        };
        buckets_[static_cast<size_t>(QuoteCategory::Beg)] = {
            "喵。（翻译：赶紧开罐头，别逼本董事长在这站着要）"
        };
        buckets_[static_cast<size_t>(QuoteCategory::BegIgnored)] = {
            "真不给啊？行，我直接躺地上撒娇打滚了，我看你忍不忍心！"
        };
        buckets_[static_cast<size_t>(QuoteCategory::BegRewarded)] = {
            "算你识相，这波深度连接勉强及格。"
        };
        buckets_[static_cast<size_t>(QuoteCategory::WallKick)] = {
            "空洞骑士看好了，什么叫顶级银点蹬墙跳！"
        };
        buckets_[static_cast<size_t>(QuoteCategory::TieBring)] = {
            "叼皮筋来了！鼠标拖着甩出去或者点一下皮筋，赶紧陪我玩！"
        };
        buckets_[static_cast<size_t>(QuoteCategory::TieReturn)] = {
            "叼回来了！别愣着，继续给本董事长扔出去！"
        };
        buckets_[static_cast<size_t>(QuoteCategory::TieSoloStart)] = {
            "行吧都在忙着打工，那本董事长自己跟自己玩捕猎皮筋！"
        };
        buckets_[static_cast<size_t>(QuoteCategory::TieStalk)] = {
            "嘘……皮筋以为我没看见它，其实它已经在狩猎范围里了。"
        };
        buckets_[static_cast<size_t>(QuoteCategory::TieBite)] = {
            "按住！啃两口！我一个耗油跟直接把皮筋嚼碎！"
        };
        buckets_[static_cast<size_t>(QuoteCategory::FeederDispense)] = {
            "霍曼出粮了！！天塌下来也别拦本董事长干饭！"
        };
        buckets_[static_cast<size_t>(QuoteCategory::FeederEat)] = {
            "库哧库哧库哧……整颗头埋碗里猛炫，勿扰！"
        };
    }
};

} // namespace nuonuo
