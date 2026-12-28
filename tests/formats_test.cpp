#include "../src/core/formats.h"
#include "../src/core/text.h"
#include <cstdio>
#include <random>
#include <set>

using namespace formats;

static int g_failed = 0;
static void Expect(const std::string &name, bool ok) {
    printf("%s %s\n", ok ? "PASS" : "FAIL", name.c_str());
    g_failed += !ok;
}
static std::string All(const List &list) {
    std::string all;
    for (const Format &format : list) all += (all.empty() ? "" : "; ") + Write(format);
    return all;
}
static void Works(List &list, const std::string &line, const std::string &expected) {
    std::string error;
    const bool ok = Edit(list, text::Words(line), error);
    Expect(line + " -> " + All(list) + (ok ? "" : " (" + error + ")"), ok && All(list) == expected);
}
static void Refused(const List &list, const std::string &line, const std::string &part) {
    List changed = list;
    std::string error;
    const bool ok = Edit(changed, text::Words(line), error);
    Expect("refuses " + line + ": " + error, !ok && error.find(part) != std::string::npos && part.empty() == error.empty() && changed == list);
}

static void OwnFormats() {
    List list;
    Works(list, "add small mp4 \"-c:v libx264 -crf 26\"", "small mp4 -c:v libx264 -crf 26");
    Works(list, "edit small + \"-preset slow\"", "small mp4 -c:v libx264 -crf 26 -preset slow");
    Works(list, "edit small + -crf 20 -pix_fmt yuv420p10le", "small mp4 -c:v libx264 -crf 20 -preset slow -pix_fmt yuv420p10le");
    Works(list, "edit SMALL \"-vcodec libx265 -vb 20M\"", "small mp4 -c:v libx265 -b:v 20M");
    Works(list, "add Web .MOV -c:v prores_ks -profile 3", "small mp4 -c:v libx265 -b:v 20M; web mov -c:v prores_ks -profile:v 3");
    Works(list, "remove small", "web mov -c:v prores_ks -profile:v 3");
    Works(list, "add old tga \"-compression_level -1\"", "web mov -c:v prores_ks -profile:v 3; old tga -c:v targa -compression_level -1");
    Works(list, "remove web", "old tga -c:v targa -compression_level -1");
    Refused(list, "add prores mov \"-c:v prores_ks\"", "prores is built in");
    Refused(list, "add PNG png \"-pred mixed\"", "png is built in");
    Refused(list, "edit h264 \"-c:v libx264\"", "h264 is built in and stays");
    Refused(list, "remove lossless", "lossless is built in");
    Refused(list, "remove nothere", "no own format 'nothere'");
    Refused(list, "add old mp4 \"-c:v libx264\"", "already a format old");
    Refused(list, "add clip avi \"-c:v libx264\"", "mp4, mov, mkv");
    Refused(list, "add 60 mp4 \"-c:v libx264\"", "starts with a letter");
    Refused(list, "add a,b mp4 \"-c:v libx264\"", "cannot be the name");
    Refused(list, "add ../a mp4 \"-c:v libx264\"", "cannot be the name");
    Refused(list, "add default mp4 \"-c:v libx264\"", "cannot be the name");
    Refused(list, "add aaaaaaaaaaaaaaaaaaaaa mp4 \"-c:v libx264\"", "1 to 20");
    Refused(list, "add clip mp4 \"-crf 20\"", "need an encoder");
    Refused(list, "add clip png \"-c:v libx264\"", "-c:v must be one of: png");
    Refused(list, "add clip png \"-c:v targa\"", "need -c:v png");
    Refused(list, "add clip png \"-c:a aac\"", "no sound");
    Refused(list, "add clip mp4 \"-c:v png\"", "libx264");
    for (const char *line : {"", "add", "add clip", "add clip mp4", "edit", "edit old", "edit old +", "remove", "remove old b", "paint old"}) Refused(list, line, "");
    for (size_t i = list.size(); i < kMostOwn; i++) list.push_back(list[0]), list.back().name = "f" + std::to_string(i);
    Refused(list, "add more mp4 \"-c:v libx264\"", "at most 32");
}

static void SafeOptions() {
    std::string error;
    for (const char *option : {"-crf 20", "-qp 0", "-q:v 65", "-b:v 20M", "-maxrate 30M", "-bufsize 60M", "-preset slow", "-tune film", "-profile:v high", "-level 5.1",
                               "-pix_fmt yuv444p", "-g 1", "-bf 0", "-pred median", "-compression_level 9", "-tag:v hvc1", "-c:a flac", "-b:a 320k", "-acodec aac", "-ab 192k", "-qscale:v 3", "-vtag avc1"}) {
        List list;
        Expect(std::string("allows ") + option + error, Read(list, std::string("a mkv -c:v libx264 ") + option, error) && list[0].options.size() == 2);
    }
    for (const auto &[options, named] : {std::pair{"-x264-params stats=file.log", "-x264-params"}, {"-passlogfile file", "-passlogfile"}, {"-pass 1", "-pass"}, {"-i other.mp4", "-i"},
                                         {"-f mpegts", "-f"}, {"-vf movie=a.mp4", "-vf"}, {"-map 0", "-map"}, {"-filter_complex a", "-filter_complex"}, {"-y", "-y"}, {"other.mp4", "other.mp4"},
                                         {"-crf 20 other.mp4", "other.mp4"}, {"-crf", "-crf"}, {"-crf -i", "-crf"}, {"-crf 2;0", "-crf"}, {"-crf $HOME", "-crf"}, {"-preset /tmp/a", "-preset"},
                                         {"-preset a'b", "-preset"}, {"-preset `ls`", "-preset"}, {"-preset a|b", "-preset"}, {"-preset a=b", "-preset"}, {"-preset a:b", "-preset"}, {"-preset a%d", "-preset"},
                                         {"-preset aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", "-preset"}, {"-c:v libaom-av1", "libaom-av1"}, {"-c:v copy", "copy"}, {"-pix_fmt pal8", "pal8"},
                                         {"-c:a copy", "copy"}, {"-CRF 20", "-CRF"}, {"--crf 20", "--crf"}, {"- 20", "-"}, {"-attach file", "-attach"}, {"-dump_attachment:t a", "-dump_attachment:t"},
                                         {"-vstats_file a", "-vstats_file"}, {"-progress http://a", "-progress"}, {"-report 1", "-report"}, {"-preset \xd1\x84", "-preset"}, {"\"-crf 20\"", "\"-crf"}}) {
        List list;
        const bool ok = Read(list, std::string("a mp4 -c:v libx264 ") + options, error);
        Expect(std::string("refuses ") + options + ": " + error, !ok && list.empty() && error.find(named) != std::string::npos);
    }
}

static void DamagedLines() {
    const std::set<std::string> allowed = {"-c:v", "-crf", "-qp", "-q:v", "-b:v", "-maxrate", "-bufsize", "-preset", "-tune", "-profile:v", "-level", "-pix_fmt",
                                           "-g", "-bf", "-pred", "-compression_level", "-tag:v", "-c:a", "-b:a"};
    const std::vector<std::string> good = {"small mp4 -c:v libx264 -crf 26 -preset slow -b:a 192k", "a mov -c:v prores_ks -profile:v 4 -pix_fmt yuva444p10le", "p tiff -compression_level 3"};
    std::mt19937 random(1);
    int read = 0, unsafe = 0, changed = 0;
    for (int i = 0; i < 10000; i++) {
        std::string line = good[random() % good.size()], error;
        for (int damage = int(random() % 3) + 1; damage > 0 && !line.empty(); damage--) {
            const size_t at = random() % line.size();
            if (random() % 3 == 0) line.erase(at, random() % 6 + 1);
            else if (random() % 2) line[at] = char(random());
            else line.insert(at, 1, " -;/$\"'.\\\n=:%"[random() % 14]);
        }
        List list, again;
        if (!Read(list, line, error)) {
            unsafe += error.empty() || !list.empty();
            continue;
        }
        read++;
        for (const auto &[option, value] : list[0].options)
            unsafe += !allowed.count(option) || value.empty() || value.size() > 32 || value.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._+-") != std::string::npos;
        changed += !Read(again, Write(list[0]), error) || again != list;
        PixelsOf(list[0], Source::Clear), KeepsTransparency(list[0]);
    }
    Expect("10,000 damaged lines: " + std::to_string(read) + " can still be read, none is unsafe, all are written as they were read", read > 100 && !unsafe && !changed);
}

static void NamesWithCommas() {
    Names names;
    std::string error;
    Expect("one name", ReadNames("prores", names, error) && names == Names{"prores"});
    Expect("four names", ReadNames("prores,Small,png,hevc", names, error) && names == Names{"prores", "small", "png", "hevc"} && WriteNames(names) == "prores,small,png,hevc");
    for (const char *text : {"", ",", "prores,", ",prores", "prores,,png", "a b", "prores,prores", "prores,PRORES", "default", "a,b,c,d,e"})
        Expect(std::string("refuses '") + text + "': " + (ReadNames(text, names, error) ? "no" : error), !ReadNames(text, names, error));
    Expect("unknown: " + (Exist({"prores", "small"}, {}, error) ? "no" : error), error == "unknown format 'small'. There are: h264, prores, hevc, prores4444, lossless, png");
}

static void Transparency() {
    List list;
    std::string error;
    for (const char *line : {"a mov -c:v prores_ks -profile:v 4", "b mov -c:v prores_ks -profile:v hq", "c mov -c:v prores_ks -profile:v 4 -pix_fmt yuv444p10le", "d mkv -c:v ffv1", "e tga -compression_level 1", "f bmp -g 1", "g mkv -c:v libvpx-vp9 -pix_fmt yuva420p"})
        Read(list, line, error);
    for (const auto &[name, keeps] : {std::pair{"h264", false}, {"prores", false}, {"hevc", false}, {"prores4444", true}, {"lossless", true}, {"png", true}, {"a", true}, {"b", false}, {"c", false}, {"d", true}, {"e", true}, {"f", false}, {"g", true}})
        Expect(std::string(name) + (keeps ? " keeps" : " has no") + " transparency", KeepsTransparency(*Find(list, name)) == keeps);
}

int main() {
    OwnFormats();
    SafeOptions();
    DamagedLines();
    NamesWithCommas();
    Transparency();
    return g_failed != 0;
}
