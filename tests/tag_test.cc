// arc_tag writes FLAC and MP3 tags with no third-party code. TagLib is used here ONLY as the reader that checks
// what was written (the way FreeType is the oracle of the font engine): what we write must read back identically,
// and the audio bytes must never change.
#include <taglib/fileref.h>
#include <taglib/tfile.h>
#include <taglib/tpropertymap.h>
#include <taglib/tvariant.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <random>
#include <string>
#include <vector>

#include "arc/tag.hh"

namespace fs = std::filesystem;
using Bytes = std::vector<uint8_t>;
using Props = std::map<std::string, std::vector<std::string>>;

static int g_fail = 0, g_checks = 0;
#define CHECK(c, msg) do { ++g_checks; if (!(c)) { ++g_fail; std::fprintf(stderr, "FAIL %s:%d  %s\n", __FILE__, __LINE__, msg); } } while (0)

static std::mt19937 rng(12345);
static Bytes random_bytes(size_t n) { Bytes b(n); for (auto &x : b) x = (uint8_t)rng(); return b; }

static Bytes read_all(const std::string &p) {
  std::ifstream f(p, std::ios::binary); return Bytes((std::istreambuf_iterator<char>(f)), {});
}
static void write_all(const std::string &p, const Bytes &b) {
  std::ofstream f(p, std::ios::binary | std::ios::trunc); f.write((const char *)b.data(), (std::streamsize)b.size());
}

// A syntactically valid FLAC: magic, STREAMINFO (+ optional padding), then `audio` as the frame area.
static Bytes make_flac(const Bytes &audio, size_t paddingBytes) {
  Bytes v = {'f', 'L', 'a', 'C'};
  const bool pad = paddingBytes > 0;
  v.push_back(pad ? 0x00 : 0x80); v.push_back(0); v.push_back(0); v.push_back(34);
  const uint8_t si[34] = {0x10, 0, 0x10, 0, 0, 0, 0, 0, 0, 0, 0x0A, 0xC4, 0x42, 0xF0, 0, 0, 0, 0x10, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0};
  v.insert(v.end(), si, si + 34);
  if (pad) { v.push_back(0x81); v.push_back(uint8_t(paddingBytes >> 16)); v.push_back(uint8_t(paddingBytes >> 8)); v.push_back(uint8_t(paddingBytes)); v.insert(v.end(), paddingBytes, 0); }
  v.insert(v.end(), audio.begin(), audio.end());
  return v;
}
// MP3: optional leading ID3v2.4 area of `tagArea` bytes (all padding), then 40 MPEG-1 Layer III frames.
static Bytes make_mp3(size_t tagArea, Bytes *audioOut) {
  Bytes v;
  if (tagArea >= 10) {
    v = {'I', 'D', '3', 4, 0, 0};
    const uint32_t s = uint32_t(tagArea - 10);
    v.push_back((s >> 21) & 0x7F); v.push_back((s >> 14) & 0x7F); v.push_back((s >> 7) & 0x7F); v.push_back(s & 0x7F);
    v.insert(v.end(), tagArea - 10, 0);
  }
  Bytes audio;
  for (int i = 0; i < 40; ++i) { Bytes fr(417, 0); fr[0] = 0xFF; fr[1] = 0xFB; fr[2] = 0x90; fr[3] = 0x00; for (size_t k = 4; k < fr.size(); ++k) fr[k] = (uint8_t)rng(); audio.insert(audio.end(), fr.begin(), fr.end()); }
  v.insert(v.end(), audio.begin(), audio.end());
  if (audioOut) *audioOut = audio;
  return v;
}

static Props read_props(const std::string &path) {
  Props out;
  TagLib::FileRef f(path.c_str());
  if (f.isNull() || !f.file() || !f.file()->isValid()) return out;
  for (const auto &kv : f.file()->properties()) {
    auto &v = out[kv.first.to8Bit(true)];
    for (const auto &s : kv.second) v.push_back(s.to8Bit(true));
  }
  return out;
}
static bool has_picture(const std::string &path, const Bytes &data, const std::string &mime) {
  TagLib::FileRef f(path.c_str());
  if (f.isNull()) return false;
  auto pics = f.file()->complexProperties("PICTURE");
  if (pics.size() != 1) return false;
  auto m = pics.front();
  auto d = m["data"].value<TagLib::ByteVector>();
  return d.size() == data.size() && std::equal(data.begin(), data.end(), (const uint8_t *)d.data()) &&
         m["mimeType"].value<TagLib::String>().to8Bit(true) == mime;
}
static bool tail_is(const Bytes &file, const Bytes &audio) {
  return file.size() >= audio.size() && std::equal(audio.begin(), audio.end(), file.end() - (std::ptrdiff_t)audio.size());
}

static arc::TagData tags_of(std::vector<std::pair<std::string, std::string>> f) { arc::TagData t; t.fields = std::move(f); return t; }

static Bytes fake_jpeg(int w, int h) {   // SOI, SOF0 (precision 8, 3 components), EOI: enough for the dimension reader
  return {0xFF, 0xD8, 0xFF, 0xC0, 0, 17, 8, uint8_t(h >> 8), uint8_t(h), uint8_t(w >> 8), uint8_t(w), 3, 1, 0x22, 0, 2, 0x11, 1, 3, 0x11, 1, 0xFF, 0xD9};
}

static void flac_cases(const std::string &dir) {
  const std::string p = dir + "/a.flac";
  const Bytes audio = random_bytes(200000);
  write_all(p, make_flac(audio, 0));

  auto t = tags_of({{"title", "Café ☕ 日本語"}, {"ARTIST", "A"}, {"ARTIST", "B"}, {"TRACKNUMBER", "3"}, {"TRACKTOTAL", "12"}, {"bad=key", "x"}, {"EMPTY", ""}});
  t.cover = arc::CoverArt{"image/jpeg", fake_jpeg(600, 600)};
  auto r = arc::write_tags(p, t);
  CHECK(r.ok(), "flac: first write");
  Props want = {{"TITLE", {"Café ☕ 日本語"}}, {"ARTIST", {"A", "B"}}, {"TRACKNUMBER", {"3"}}, {"TRACKTOTAL", {"12"}}};
  CHECK(read_props(p) == want, "flac: properties read back (title uppercased, bad/empty keys skipped, multi-value kept in order)");
  CHECK(has_picture(p, t.cover->data, "image/jpeg"), "flac: cover reads back");
  Bytes f1 = read_all(p);
  CHECK(tail_is(f1, audio), "flac: audio bytes unchanged after a rewrite");

  // smaller tags must fit the padding left by the first write: patched in place, same size, same audio offset
  auto t2 = tags_of({{"TITLE", "short"}});
  CHECK(arc::write_tags(p, t2).ok(), "flac: second write");
  Bytes f2 = read_all(p);
  CHECK(f2.size() == f1.size(), "flac: smaller tag patched in place (file size unchanged)");
  const Props onlyTitle = {{"TITLE", {"short"}}};
  CHECK(tail_is(f2, audio) && read_props(p) == onlyTitle, "flac: in-place write reads back, audio intact");
  CHECK(read_props(p).count("ARTIST") == 0, "flac: clear_existing dropped the old fields");
  {
    TagLib::FileRef f(p.c_str());
    CHECK(f.file()->complexProperties("PICTURE").isEmpty(), "flac: clear_existing dropped the old picture");
  }

  // growing: a large cover does not fit, so the file is rewritten and gains the bytes
  auto t3 = tags_of({{"TITLE", "big"}});
  t3.cover = arc::CoverArt{"image/png", random_bytes(300000)};
  CHECK(arc::write_tags(p, t3).ok(), "flac: big cover");
  Bytes f3 = read_all(p);
  CHECK(f3.size() > f2.size() && tail_is(f3, audio) && has_picture(p, t3.cover->data, "image/png"), "flac: rewritten with the big cover, audio intact");

  // merge mode keeps existing fields and appends
  auto t4 = tags_of({{"ARTIST", "C"}});
  t4.clear_existing = false;
  CHECK(arc::write_tags(p, t4).ok(), "flac: merge write");
  Props m = read_props(p);
  CHECK(m["TITLE"] == std::vector<std::string>{"big"} && m["ARTIST"] == std::vector<std::string>{"C"}, "flac: merge keeps TITLE and adds ARTIST");
  CHECK(has_picture(p, t3.cover->data, "image/png"), "flac: merge without a new cover keeps the old picture");

  // every gap between the old header area and the new tag, 0..100 bytes either way. A gap of 1-3 bytes cannot hold a
  // padding block header and must fall back to a rewrite; anything else must still leave a valid, aligned file.
  for (size_t pad = 0; pad <= 100; ++pad) {
    write_all(p, make_flac(audio, pad));
    if (!arc::write_tags(p, tags_of({{"TITLE", "abc"}})).ok()) { CHECK(false, "flac: gap sweep write failed"); break; }
    const Props onlyAbc = {{"TITLE", {"abc"}}};
    if (!tail_is(read_all(p), audio) || read_props(p) != onlyAbc) { CHECK(false, "flac: header/audio boundary wrong for some padding size"); break; }
    // the audio must start exactly where the last metadata block ends: STREAMINFO..PADDING walk must land on it
    const Bytes f = read_all(p);
    size_t at = 4; bool last = false;
    while (!last && at + 4 <= f.size()) { last = f[at] & 0x80; at += 4 + ((size_t(f[at + 1]) << 16) | (size_t(f[at + 2]) << 8) | f[at + 3]); }
    if (f.size() - at != audio.size()) { CHECK(false, "flac: metadata blocks do not end where the audio starts"); break; }
  }

  // random lengths: every size relation between old and new header (including the 1-3 byte gap) stays valid
  for (int i = 0; i < 300; ++i) {
    write_all(p, make_flac(audio, rng() % 3 ? rng() % 3000 : 0));
    std::string title(rng() % 2500, 'x');
    for (auto &c : title) c = char('a' + rng() % 26);
    auto tt = tags_of({{"TITLE", title.empty() ? "t" : title}});
    if (!arc::write_tags(p, tt).ok()) { CHECK(false, "flac: random write failed"); break; }
    if (arc::write_tags(p, tags_of({{"TITLE", title.substr(0, rng() % (title.size() + 1)) + "z"}})).ok() == false) { CHECK(false, "flac: random 2nd write failed"); break; }
    if (!tail_is(read_all(p), audio) || read_props(p).count("TITLE") != 1) { CHECK(false, "flac: random sizes broke the file"); break; }
  }
}

static void mp3_cases(const std::string &dir) {
  const std::string p = dir + "/a.mp3";
  Bytes audio;
  write_all(p, make_mp3(0, &audio));   // no tag at all
  auto t = tags_of({{"TITLE", "Título ☕"}, {"ARTIST", "A"}, {"ARTIST", "B"}, {"ALBUM", "Al"}, {"ALBUMARTIST", "AA"}, {"GENRE", "Rock"},
                    {"TRACKNUMBER", "3"}, {"TRACKTOTAL", "12"}, {"DISCNUMBER", "1"}, {"DISCTOTAL", "2"}, {"DATE", "2020"},
                    {"RELEASEDATE", "2020-05-06"}, {"LABEL", "Lbl"}, {"UPC", "123456"}, {"ISRC", "USX9Y0000001"}, {"MEDIA", "Digital"},
                    {"COMPOSER", "Comp"}, {"COPYRIGHT", "(c)"}, {"PRODUCER", "Prod"}, {"COMMERCIALINFORMATIONURL", "https://x/y"}});
  t.cover = arc::CoverArt{"image/jpeg", fake_jpeg(500, 500)};
  CHECK(arc::write_tags(p, t).ok(), "mp3: first write");
  Props got = read_props(p);
  CHECK(got["TITLE"] == std::vector<std::string>{"Título ☕"}, "mp3: title");
  CHECK(got["ARTIST"] == (std::vector<std::string>{"A", "B"}), "mp3: two artists");
  CHECK(got["TRACKNUMBER"] == std::vector<std::string>{"3/12"}, "mp3: track number combined with the total");
  CHECK(got["DISCNUMBER"] == std::vector<std::string>{"1/2"}, "mp3: disc number combined with the total");
  CHECK(got["DATE"] == std::vector<std::string>{"2020"} && got["RELEASEDATE"] == std::vector<std::string>{"2020-05-06"}, "mp3: dates");
  CHECK(got["LABEL"] == std::vector<std::string>{"Lbl"} && got["ISRC"] == std::vector<std::string>{"USX9Y0000001"} && got["MEDIA"] == std::vector<std::string>{"Digital"}, "mp3: label, isrc, media");
  CHECK(got["UPC"] == std::vector<std::string>{"123456"} && got["PRODUCER"] == std::vector<std::string>{"Prod"} &&
        got["COMMERCIALINFORMATIONURL"] == std::vector<std::string>{"https://x/y"}, "mp3: custom fields become TXXX and read back");
  CHECK(got["GENRE"] == std::vector<std::string>{"Rock"} && got["COMPOSER"] == std::vector<std::string>{"Comp"} && got["COPYRIGHT"] == std::vector<std::string>{"(c)"} &&
        got["ALBUM"] == std::vector<std::string>{"Al"} && got["ALBUMARTIST"] == std::vector<std::string>{"AA"}, "mp3: genre, composer, copyright, album, album artist");
  CHECK(has_picture(p, t.cover->data, "image/jpeg"), "mp3: cover reads back");
  Bytes f1 = read_all(p);
  CHECK(tail_is(f1, audio), "mp3: audio bytes unchanged after prepending a tag");

  auto t2 = tags_of({{"TITLE", "s"}, {"YEAR", "1999"}});
  CHECK(arc::write_tags(p, t2).ok(), "mp3: second write");
  Bytes f2 = read_all(p);
  CHECK(f2.size() == f1.size() && tail_is(f2, audio), "mp3: smaller tag patched in place (same size, audio intact)");
  Props g2 = read_props(p);
  CHECK(g2["TITLE"] == std::vector<std::string>{"s"} && g2["DATE"] == std::vector<std::string>{"1999"} && g2.count("ARTIST") == 0, "mp3: YEAR becomes the date, old fields dropped");

  // an existing empty tag area larger than needed is reused; one that is too small is replaced
  write_all(p, make_mp3(4000, &audio));
  Bytes before = read_all(p);
  CHECK(arc::write_tags(p, tags_of({{"TITLE", "fits"}})).ok(), "mp3: write into an existing area");
  Bytes after = read_all(p);
  CHECK(after.size() == before.size() && tail_is(after, audio), "mp3: existing area reused");
  write_all(p, make_mp3(20, &audio));
  CHECK(arc::write_tags(p, tags_of({{"TITLE", "does not fit in twenty bytes"}})).ok() && tail_is(read_all(p), audio) && read_props(p)["TITLE"].size() == 1, "mp3: too-small area replaced");

  // a tag over 2 MB needs every syncsafe size byte (the frame size and the tag size both)
  write_all(p, make_mp3(0, &audio));
  auto tb = tags_of({{"TITLE", "huge cover"}});
  tb.cover = arc::CoverArt{"image/png", random_bytes(3u << 20)};
  CHECK(arc::write_tags(p, tb).ok() && tail_is(read_all(p), audio) && has_picture(p, tb.cover->data, "image/png") && read_props(p)["TITLE"].size() == 1,
        "mp3: 3 MB cover (multi-byte syncsafe sizes)");

  arc::TagData merge; merge.clear_existing = false;
  CHECK(!arc::write_tags(p, merge).ok(), "mp3: merge mode is refused rather than silently wrong");
}

static void error_cases(const std::string &dir) {
  auto refused = [&](const std::string &name, const Bytes &content, const char *what) {
    const std::string p = dir + "/" + name;
    write_all(p, content);
    const bool bad = !arc::write_tags(p, tags_of({{"TITLE", "x"}})).ok();
    CHECK(bad, what);
    CHECK(read_all(p) == content, "a refused file is left byte-for-byte untouched");
  };
  refused("text.flac", Bytes{'h', 'e', 'l', 'l', 'o', ' ', 'w', 'o', 'r', 'l', 'd'}, "non-audio refused");
  refused("empty.flac", Bytes{}, "empty file refused");
  refused("tiny.flac", Bytes{'f', 'L', 'a'}, "3-byte file refused");
  refused("ogg.ogg", Bytes{'O', 'g', 'g', 'S', 0, 0, 0, 0}, "unsupported format refused");
  Bytes bad = make_flac(random_bytes(100), 0);
  bad[5] = 0xFF; bad[6] = 0xFF; bad[7] = 0xFF;   // STREAMINFO claims 16 MB
  refused("len.flac", bad, "block longer than the file refused");
  Bytes noinfo = make_flac(random_bytes(100), 0);
  noinfo[4] = 0x80 | 4;   // first block is not STREAMINFO
  refused("noinfo.flac", noinfo, "FLAC without STREAMINFO first refused");
  Bytes id3 = {'I', 'D', '3', 4, 0, 0, 0x7F, 0x7F, 0x7F, 0x7F, 1, 2, 3};
  refused("big.mp3", id3, "ID3 size past the end refused");
  CHECK(!arc::write_tags(dir + "/missing.flac", tags_of({{"TITLE", "x"}})).ok(), "missing file refused");

  // fuzz: mutate the first 80 bytes of valid files; never crash, and an error never changes the file
  for (int round = 0; round < 3000; ++round) {
    const bool flac = round & 1;
    Bytes b = flac ? make_flac(random_bytes(500), rng() % 100) : make_mp3(rng() % 200, nullptr);
    for (int k = 0, n = 1 + rng() % 4; k < n; ++k) b[rng() % std::min<size_t>(b.size(), 80)] = (uint8_t)rng();
    const std::string p = dir + "/fz.bin";
    write_all(p, b);
    const bool ok = arc::write_tags(p, tags_of({{"TITLE", "fuzz"}})).ok();
    if (!ok && read_all(p) != b) { CHECK(false, "fuzz: an error modified the file"); break; }
  }
}

int main() {
  const std::string dir = (fs::temp_directory_path() / "arc_tag_test").string();
  fs::remove_all(dir); fs::create_directories(dir);
  flac_cases(dir);
  mp3_cases(dir);
  error_cases(dir);
  fs::remove_all(dir);
  std::printf("%d checks, %d failed\n", g_checks, g_fail);
  return g_fail ? 1 : 0;
}
