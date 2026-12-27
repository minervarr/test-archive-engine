// arc::json against nlohmann/json as the oracle (system copy, test-only): the same documents must be accepted and
// rejected, and an accepted document must dump to the same bytes.
#include <nlohmann/json.hpp>

#include <cstdio>
#include <random>
#include <string>

#include "arc/json.hh"

using nl = nlohmann::json;
static int g_fail = 0, g_checks = 0;
#define CHECK(c, msg) do { ++g_checks; if (!(c)) { ++g_fail; std::fprintf(stderr, "FAIL %s:%d  %s\n", __FILE__, __LINE__, msg); } } while (0)

// 0 = both reject, 1 = both accept and agree, -1 = disagreement (reported)
static int compare(const std::string &text) {
    nl o = nl::parse(text, nullptr, false);
    arc::json::Value v = arc::json::Value::parse(text, false);
    bool oa = !o.is_discarded(), va = !v.is_discarded();
    if (oa != va) {
        ++g_fail; ++g_checks;
        std::string hex;
        for (unsigned char ch : text.substr(0, 60)) { char b[8]; std::snprintf(b, sizeof b, ch >= 0x20 && ch < 0x7f ? "%c" : "<%02x>", ch); hex += b; }
        std::fprintf(stderr, "FAIL accept mismatch (oracle %d, ours %d): %s\n", oa, va, hex.c_str());
        return -1;
    }
    if (!oa) return 0;
    std::string a = o.dump(), b = v.dump();
    bool same = a == b;
    if (!same) {   // number formatting of doubles may differ in spelling; compare by re-parsing the oracle form
        same = nl::parse(b, nullptr, false) == o;
    }
    ++g_checks;
    if (!same) { ++g_fail; std::fprintf(stderr, "FAIL dump mismatch:\n  oracle %.200s\n  ours   %.200s\n", a.c_str(), b.c_str()); return -1; }
    if (o.dump(2) != v.dump(2) && nl::parse(v.dump(2), nullptr, false) != o) {
        ++g_fail; std::fprintf(stderr, "FAIL pretty dump mismatch: %.120s\n", text.c_str());
        return -1;
    }
    return 1;
}

static std::mt19937 rng(777);
static std::string rnd_string() {
    static const char *pieces[] = {"a", "Z", " ", "é", "日本", "😀", "\\n", "\\u00e9", "\\ud83d\\ude00", "\\\"", "\\\\", "\\/", "\\t", "x y", "\\u0001"};
    std::string s = "\"";
    for (int n = rng() % 6; n > 0; --n) s += pieces[rng() % (sizeof pieces / sizeof *pieces)];
    return s + "\"";
}
static std::string rnd_value(int depth) {
    switch (rng() % (depth > 3 ? 6 : 8)) {
        case 0: return "null";
        case 1: return (rng() & 1) ? "true" : "false";
        case 2: return std::to_string((int64_t)(rng() % 2000000) - 1000000);
        case 3: { char b[40]; std::snprintf(b, sizeof b, "%.*g", 1 + (int)(rng() % 15), ((double)rng() / 1000.0) * ((rng() & 1) ? 1 : -1)); return b; }
        case 4: return std::to_string((long long)rng() * (long long)rng());
        case 5: return rnd_string();
        case 6: { std::string s = "["; int n = rng() % 5; for (int i = 0; i < n; ++i) { if (i) s += ","; s += rnd_value(depth + 1); } return s + "]"; }
        default: { std::string s = "{"; int n = rng() % 5; for (int i = 0; i < n; ++i) { if (i) s += ","; s += "\"k" + std::to_string(rng() % 6) + "\":" + rnd_value(depth + 1); } return s + "}"; }
    }
}

int main() {
    // Fixed corpus: valid and invalid.
    const char *corpus[] = {
        "null", "true", "false", "0", "-0", "1", "-12", "1.5", "1e3", "1E-3", "-1.25e+2", "0.1", "123456789012345678",
        "\"\"", "\"abc\"", "\"\\u00e9\"", "\"\\ud83d\\ude00\"", "[]", "{}", " [ 1 , 2 ] ", "{\"a\":1,\"a\":2}",
        "{\"b\":[1,{\"c\":null}],\"a\":\"x\"}", "\"\xc3\xa9\"", "\t\r\n 7 \n",
        "", " ", "{", "[", "[1,]", "{\"a\":}", "{\"a\" 1}", "{a:1}", "[1 2]", "01", "+1", "1.", ".5", "1e", "1e+", "-",
        "tru", "nul", "True", "\"abc", "\"\\x\"", "\"\\u12\"", "\"\\ud800\"", "\"\\udc00\"", "\"\\ud800\\u0041\"",
        "\"\x01\"", "\"\xff\"", "\"\xc3\"", "\"\xc0\xaf\"", "\"\xed\xa0\x80\"", "\"\xf4\x90\x80\x80\"", "[1] x", "{}{}", "'a'",
        "\"\\u0000\"", "[[[[[[[[[[1]]]]]]]]]]",
    };
    for (const char *c : corpus) compare(c);

    // Typed access, like the model adapters use it.
    {
        auto v = arc::json::Value::parse(R"({"i":7,"d":2.5,"s":"x","b":true,"n":null,"a":[1,2,3],"o":{"k":"v"},"big":12345678901})");
        CHECK(v.at("i").get<int>() == 7, "int");
        CHECK(v.at("i").get<double>() == 7.0, "int as double");
        CHECK(v.at("d").get<double>() == 2.5, "double");
        CHECK(v.at("d").get<int>() == 2, "double as int truncates like nlohmann");
        CHECK(v.at("s").get<std::string>() == "x", "string");
        CHECK(v.at("b").get<bool>(), "bool");
        CHECK(v.at("big").get<int64_t>() == 12345678901LL, "int64");
        CHECK((v.at("a").get<std::vector<int>>() == std::vector<int>{1, 2, 3}), "vector");
        CHECK(!v.at("n").get<std::optional<int>>().has_value(), "optional null");
        CHECK(v.at("i").get<std::optional<int>>().value() == 7, "optional value");
        CHECK(v.at("n").get<std::shared_ptr<int>>() == nullptr, "shared_ptr null");
        CHECK(*v.at("i").get<std::shared_ptr<int>>() == 7, "shared_ptr value");
        CHECK(v.value("s", std::string("d")) == "x", "value present");
        CHECK(v.value("zz", std::string("d")) == "d", "value absent");
        CHECK(v.value("zz", 5) == 5, "value int absent");
        bool threw = false;
        try { v.at("s").get<int>(); } catch (const arc::json::Error &) { threw = true; }
        CHECK(threw, "string->int throws");
        threw = false;
        try { v.at("i").get<std::string>(); } catch (const arc::json::Error &) { threw = true; }
        CHECK(threw, "int->string throws");
        threw = false;
        try { v.at("nokey"); } catch (const arc::json::Error &) { threw = true; }
        CHECK(threw, "missing key throws");
        CHECK(v.find("n") && v.find("n")->is_null(), "find null");
        CHECK(v.find("nokey") == nullptr, "find absent");
        CHECK(arc::json::Value::parse("{\"a\":1,\"a\":2}").at("a").get<int>() == 2, "last duplicate wins");
        CHECK(arc::json::Value::parse("[1,\"a\",null,2.5,true]").dump() == "[1,\"a\",null,2.5,true]", "compact dump");
        arc::json::Value b;
        b["x"] = 1;
        b["y"] = arc::json::Value::array();
        b["y"].push_back("s");
        CHECK(b.dump() == "{\"x\":1,\"y\":[\"s\"]}", "building");
    }

    // Deep nesting is rejected, not a stack overflow.
    {
        std::string deep(100000, '[');
        CHECK(arc::json::Value::parse(deep, false).is_discarded(), "100000-deep array rejected");
    }

    // Random valid documents and byte-level mutations of them.
    int accepted = 0, rejected = 0;
    for (int i = 0; i < 20000; ++i) {
        std::string t = rnd_value(0);
        if (compare(t) == 1) ++accepted;
        for (int m = 0; m < 3 && !t.empty(); ++m) {
            std::string u = t;
            size_t pos = rng() % u.size();
            switch (rng() % 3) {
                case 0: u[pos] = (char)(1 + rng() % 255); break;   // no NUL: nlohmann stops reading at one
                case 1: u.erase(pos, 1 + rng() % 3); break;
                default: u.insert(pos, 1, "{}[],:\"\\ -.e0"[rng() % 13]); break;
            }
            if (compare(u) == 0) ++rejected;
        }
    }
    CHECK(accepted > 10000 && rejected > 1000, "fuzz exercised both outcomes");

    std::printf("arc_json_test: %d checks, %d failed (fuzz: %d accepted, %d rejected)\n", g_checks, g_fail, accepted, rejected);
    return g_fail ? 1 : 0;
}
