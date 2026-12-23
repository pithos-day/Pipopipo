#include "core/score.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <optional>
#include <set>
#include <tuple>

#include <nlohmann/json.hpp>

namespace pipopipo {
namespace {

using Json = nlohmann::json;

constexpr double controlStepBeats = 1.0 / 24;
// 音程の滑らかさは耳につきやすいので、CC より細かく刻む
constexpr double bendStepBeats = 1.0 / 192;
// MIDI の既定。多くの音源がこの幅で反応する
constexpr double bendRangeSemitones = 2;

class Reader {
public:
    void fail(const std::string& path, const std::string& message) {
        errors += (errors.empty() ? "" : "\n") + path + ": " + message;
    }

    bool failed() const { return !errors.empty(); }

    void throwIfFailed() const {
        if (failed())
            throw ScoreError(errors);
    }

    // 綴り間違いが黙って無視されないよう、知らないキーはエラーにする
    bool object(const Json& json, const std::string& path, std::initializer_list<std::string_view> keys) {
        if (!json.is_object()) {
            fail(path, "オブジェクトではありません");
            return false;
        }
        for (const auto& [key, value] : json.items())
            if (std::find(keys.begin(), keys.end(), key) == keys.end())
                fail(path, "知らないキーです: " + key);
        return true;
    }

    double number(const Json& json, const std::string& path, double min, double max) {
        if (!json.is_number()) {
            fail(path, "数値ではありません");
            return min;
        }
        const auto value = json.get<double>();
        if (!(value >= min && value <= max))
            fail(path,
                 "範囲外です: " + json.dump() + " (" + Json(min).dump() + " から " + Json(max).dump() + ")");
        return value;
    }

    double number(const Json& parent, const char* key, const std::string& path, double fallback, double min,
                  double max) {
        return parent.contains(key) ? number(parent[key], path + "." + key, min, max) : fallback;
    }

    std::string text(const Json& parent, const char* key, const std::string& path) {
        if (!parent.contains(key) || !parent[key].is_string() || parent[key].get<std::string>().empty()) {
            fail(path + "." + key, "空でない文字列が必要です");
            return {};
        }
        return parent[key].get<std::string>();
    }

private:
    std::string errors;
};

std::string at(const std::string& path, std::size_t index) {
    return path + "[" + std::to_string(index) + "]";
}

constexpr double maxBeats = 100000;
constexpr double maxSeconds = 7200;
constexpr double minTempo = 10;
constexpr double maxTempo = 400;
// tempo を手で合わせていれば、これより大きくずれることはまずない
constexpr double maxQuietStretch = 0.1;

std::optional<Note> readNote(Reader& reader, const Json& json, const std::string& path) {
    if (!json.is_array() || json.size() != 4) {
        reader.fail(path, "[開始拍, 長さ, 音程, ベロシティ] の形ではありません");
        return std::nullopt;
    }
    Note note;
    note.start = reader.number(json[0], at(path, 0), 0, maxBeats);
    note.length = reader.number(json[1], at(path, 1), 0.001, maxBeats);
    if (json[2].is_string()) {
        note.pitch = parsePitch(json[2].get<std::string>());
        if (note.pitch < 0)
            reader.fail(at(path, 2), "音名を読めません: " + json[2].dump());
    } else {
        note.pitch = static_cast<int>(reader.number(json[2], at(path, 2), 0, 127));
    }
    note.velocity = static_cast<int>(reader.number(json[3], at(path, 3), 1, 127));
    return note;
}

Curve readCurve(Reader& reader, const Json& points, const std::string& path, double min, double max) {
    Curve curve;
    if (!points.is_array() || points.empty()) {
        reader.fail(path, "[[拍, 値], ...] の形ではありません");
        return curve;
    }
    for (std::size_t i = 0; i < points.size(); ++i) {
        const auto pointPath = at(path, i);
        if (!points[i].is_array() || points[i].size() != 2) {
            reader.fail(pointPath, "[拍, 値] の形ではありません");
            continue;
        }
        const ControlPoint point{reader.number(points[i][0], at(pointPath, 0), 0, maxBeats),
                                 reader.number(points[i][1], at(pointPath, 1), min, max)};
        if (!curve.empty() && point.beat < curve.back().beat)
            reader.fail(pointPath, "拍が前の点より戻っています");
        curve.push_back(point);
    }
    return curve;
}

// 拍 0 は常に 0 秒。[0, 0] は書いても書かなくてもよい
std::vector<SyncPoint> readSync(Reader& reader, const Json& json) {
    std::vector<SyncPoint> points;
    if (!json.is_array() || json.empty()) {
        reader.fail("sync", "[[拍, 秒], ...] の形ではありません");
        return points;
    }
    SyncPoint previous;
    for (std::size_t i = 0; i < json.size(); ++i) {
        const auto path = at("sync", i);
        if (!json[i].is_array() || json[i].size() != 2) {
            reader.fail(path, "[拍, 秒] の形ではありません");
            continue;
        }
        const SyncPoint point{reader.number(json[i][0], at(path, 0), 0, maxBeats),
                              reader.number(json[i][1], at(path, 1), 0, maxSeconds)};
        if (i == 0 && point.beat == 0 && point.seconds == 0)
            continue;
        if (point.beat <= previous.beat || point.seconds <= previous.seconds) {
            reader.fail(path, "拍と秒は、どちらも前の点より大きくしてください (拍 0 は 0 秒)");
            continue;
        }
        points.push_back(point);
        previous = point;
    }
    return points;
}

TempoMap readTempo(Reader& reader, const Json& json) {
    Curve tempo{{0, 120}};
    if (json.contains("tempo") && json["tempo"].is_array())
        tempo = readCurve(reader, json["tempo"], "score.tempo", minTempo, maxTempo);
    else
        tempo[0].value = reader.number(json, "tempo", "score", 120, minTempo, maxTempo);
    const auto sync = json.contains("sync") ? readSync(reader, json["sync"]) : std::vector<SyncPoint>{};
    // 値が間違っていると、秒に直す計算ができない
    if (reader.failed())
        return {};
    TempoMap map(tempo, sync);
    for (const auto& section : map.sections())
        if (section.slowest < minTempo || section.fastest > maxTempo)
            reader.fail("sync",
                        describe(section) + "。伸縮した後のテンポが範囲外です: " +
                            Json(section.slowest < minTempo ? section.slowest : section.fastest).dump() +
                            " (10 から 400)");
    return map;
}

void readControls(Reader& reader, const Json& json, const std::string& path, Track& track) {
    if (!json.is_object()) {
        reader.fail(path, "オブジェクトではありません");
        return;
    }
    for (const auto& [key, points] : json.items()) {
        const auto controlPath = path + "." + key;
        const bool isNumber =
            !key.empty() && key.size() <= 3 &&
            std::all_of(key.begin(), key.end(), [](char c) { return c >= '0' && c <= '9'; });
        // 120 以降は音色ではなく「全消音」などの命令
        if (!isNumber || std::stoi(key) > 119) {
            reader.fail(controlPath, "CC 番号は 0 から 119 で指定してください");
            continue;
        }
        track.controls[std::stoi(key)] = readCurve(reader, points, controlPath, 0, 127);
    }
}

// 同じ音程が重なると、先の音のノートオフが後の音まで止めてしまう
void checkOverlaps(Reader& reader, const Track& track, const std::string& path) {
    auto notes = track.notes;
    std::sort(notes.begin(), notes.end(), [](const Note& a, const Note& b) {
        return std::tie(a.pitch, a.start) < std::tie(b.pitch, b.start);
    });
    for (std::size_t i = 1; i < notes.size(); ++i)
        if (notes[i].pitch == notes[i - 1].pitch &&
            notes[i].start < notes[i - 1].start + notes[i - 1].length - 1e-6)
            reader.fail(path, "音程 " + std::to_string(notes[i].pitch) + " の音が " +
                                  Json(notes[i].start).dump() + " 拍目で前の音と重なっています");
}

Track readTrack(Reader& reader, const Json& json, const std::string& path) {
    Track track;
    if (!reader.object(json, path, {"name", "instrument", "gainDb", "pan", "reverb", "notes", "cc", "bend"}))
        return track;
    track.name = reader.text(json, "name", path);
    // 出力ファイル名になるため
    if (track.name.find('/') != std::string::npos || track.name.starts_with('.') || track.name == "mix" ||
        track.name == "reverb")
        reader.fail(path + ".name", "ファイル名に使えない名前です: " + track.name);
    track.instrument = reader.text(json, "instrument", path);
    track.gainDb = reader.number(json, "gainDb", path, 0, -60, 24);
    track.pan = reader.number(json, "pan", path, 0, -1, 1);
    track.reverb = reader.number(json, "reverb", path, 0, 0, 1);
    if (!json.contains("notes") || !json["notes"].is_array() || json["notes"].empty()) {
        reader.fail(path + ".notes", "1 つ以上の音が必要です");
        return track;
    }
    for (std::size_t i = 0; i < json["notes"].size(); ++i)
        if (const auto note = readNote(reader, json["notes"][i], at(path + ".notes", i)))
            track.notes.push_back(*note);
    checkOverlaps(reader, track, path + ".notes");
    if (json.contains("cc"))
        readControls(reader, json["cc"], path + ".cc", track);
    if (json.contains("bend"))
        track.bend = readCurve(reader, json["bend"], path + ".bend", -bendRangeSemitones, bendRangeSemitones);
    return track;
}

std::optional<Ending> readEnding(Reader& reader, const Json& json, const std::string& path,
                                 double tailSeconds) {
    if (!reader.object(json, path, {"mode", "seconds", "fadeSeconds"}))
        return std::nullopt;
    Ending ending;
    const auto mode = reader.text(json, "mode", path);
    if (mode == "loop")
        ending.mode = Ending::Mode::loop;
    else if (mode == "cut")
        ending.mode = Ending::Mode::cut;
    else if (!mode.empty() && mode != "natural")
        reader.fail(path + ".mode", "natural、loop、cut のどれかで指定してください: " + mode);
    if (!json.contains("seconds"))
        reader.fail(path + ".seconds", "曲の長さ (秒) が必要です");
    ending.seconds = reader.number(json, "seconds", path, 1, 1, 7200);
    if (ending.mode == Ending::Mode::loop && json.contains("fadeSeconds"))
        reader.fail(path + ".fadeSeconds", "loop では使えません");
    ending.fadeSeconds = reader.number(json, "fadeSeconds", path, 0.5, 0, 60);
    if (ending.fadeSeconds > ending.seconds + tailSeconds)
        reader.fail(path + ".fadeSeconds", "曲の長さを超えています");
    return ending;
}

std::vector<EqBand> readEq(Reader& reader, const Json& json, const std::string& path) {
    std::vector<EqBand> bands;
    if (!json.is_array()) {
        reader.fail(path, "[{\"hz\": ..., \"gainDb\": ..., \"q\": ...}, ...] の形ではありません");
        return bands;
    }
    for (std::size_t i = 0; i < json.size(); ++i) {
        const auto bandPath = at(path, i);
        if (!reader.object(json[i], bandPath, {"hz", "gainDb", "q"}))
            continue;
        for (const auto* key : {"hz", "gainDb"})
            if (!json[i].contains(key))
                reader.fail(bandPath + "." + key, "数値が必要です");
        bands.push_back({reader.number(json[i], "hz", bandPath, 1000, 10, 20000),
                         reader.number(json[i], "gainDb", bandPath, 0, -24, 24),
                         reader.number(json[i], "q", bandPath, 1, 0.1, 20)});
    }
    return bands;
}

std::optional<Master> readMaster(Reader& reader, const Json& json, const std::string& path) {
    if (!reader.object(json, path, {"lufs", "peakDb", "rangeDb", "highpassHz", "eq", "formats"}))
        return std::nullopt;
    Master master;
    master.lufs = reader.number(json, "lufs", path, master.lufs, -60, -5);
    master.peakDb = reader.number(json, "peakDb", path, master.peakDb, -20, 0);
    if (json.contains("rangeDb"))
        master.rangeDb = reader.number(json, "rangeDb", path, 0, 1, 60);
    if (json.contains("highpassHz"))
        master.highpassHz = reader.number(json, "highpassHz", path, 0, 10, 1000);
    if (json.contains("eq"))
        master.eq = readEq(reader, json["eq"], path + ".eq");
    if (json.contains("formats")) {
        const auto& formats = json["formats"];
        const auto has = [&](const char* name) {
            return std::find(formats.begin(), formats.end(), name) != formats.end();
        };
        master.flac = formats.is_array() && has("flac");
        master.mp3 = formats.is_array() && has("mp3");
        if (!formats.is_array() || formats.empty() ||
            std::any_of(formats.begin(), formats.end(),
                        [](const Json& name) { return name != "flac" && name != "mp3"; }))
            reader.fail(path + ".formats", "\"flac\" と \"mp3\" を並べて指定してください: " + formats.dump());
    }
    return master;
}

// 折れ線を細かい段に分け、値が変わるところだけを渡す
template <typename Convert, typename Add>
void sampleCurve(const Curve& curve, double stepBeats, Convert convert, Add add) {
    int previous = -1;
    const auto sample = [&](double beat) {
        const int value = convert(interpolate(curve, beat));
        if (value != previous)
            add(beat, value);
        previous = value;
    };
    // 最初の点より前から鳴る音にも、最初の値を効かせる
    sample(0);
    const auto steps = static_cast<int>((curve.back().beat - curve.front().beat) / stepBeats);
    for (int i = 0; i <= steps; ++i)
        sample(curve.front().beat + i * stepBeats);
    sample(curve.back().beat);
}

} // namespace

int parsePitch(std::string_view name) {
    constexpr std::string_view letters = "CDEFGAB";
    constexpr std::array semitones{0, 2, 4, 5, 7, 9, 11};
    if (name.empty())
        return -1;
    const auto letter = letters.find(name[0]);
    if (letter == std::string_view::npos)
        return -1;
    int pitch = semitones[letter];
    name.remove_prefix(1);
    if (!name.empty() && (name[0] == '#' || name[0] == 'b')) {
        pitch += name[0] == '#' ? 1 : -1;
        name.remove_prefix(1);
    }
    const bool negative = !name.empty() && name[0] == '-';
    if (negative)
        name.remove_prefix(1);
    if (name.size() != 1 || name[0] < '0' || name[0] > '9')
        return -1;
    const int octave = (name[0] - '0') * (negative ? -1 : 1);
    pitch += (octave + 1) * 12;
    return pitch >= 0 && pitch <= 127 ? pitch : -1;
}

Score parseScore(std::string_view text) {
    Json json;
    try {
        json = Json::parse(text);
    } catch (const Json::parse_error& error) {
        throw ScoreError(std::string("JSON として読めません: ") + error.what());
    }

    Reader reader;
    Score score;
    if (reader.object(json, "score",
                      {"tempo", "sync", "tailSeconds", "reverbSeconds", "end", "master", "tracks"})) {
        score.tempo = readTempo(reader, json);
        score.tailSeconds = reader.number(json, "tailSeconds", "score", 3, 0, 60);
        score.reverbSeconds = reader.number(json, "reverbSeconds", "score", 2, 0.1, 20);
        if (json.contains("end"))
            score.end = readEnding(reader, json["end"], "end", score.tailSeconds);
        if (json.contains("master"))
            score.master = readMaster(reader, json["master"], "master");
        if (!json.contains("tracks") || !json["tracks"].is_array() || json["tracks"].empty()) {
            reader.fail("tracks", "1 つ以上のトラックが必要です");
        } else {
            std::set<std::string> names;
            for (std::size_t i = 0; i < json["tracks"].size(); ++i) {
                const auto path = at("tracks", i);
                score.tracks.push_back(readTrack(reader, json["tracks"][i], path));
                const auto& name = score.tracks.back().name;
                if (!name.empty() && !names.insert(name).second)
                    reader.fail(path + ".name", "トラック名が重複しています: " + name);
            }
        }
    }
    reader.throwIfFailed();
    return score;
}

std::vector<MidiEvent> toMidiEvents(const Track& track, const TempoMap& tempo) {
    // 同じ時刻では、前の音を止める → CC とピッチベンド → 次の音の順に送る
    enum Order { noteOff, control, noteOn };
    struct Pending {
        double beat;
        Order order;
        std::array<std::uint8_t, 3> data;
    };
    const auto byte = [](int value) { return static_cast<std::uint8_t>(value); };

    std::vector<Pending> pending;
    for (const auto& note : track.notes) {
        pending.push_back({note.start, noteOn, {0x90, byte(note.pitch), byte(note.velocity)}});
        pending.push_back({note.start + note.length, noteOff, {0x80, byte(note.pitch), 0}});
    }
    for (const auto& [number, curve] : track.controls) {
        sampleCurve(
            curve, controlStepBeats, [](double value) { return static_cast<int>(std::lround(value)); },
            [&, id = byte(number)](double beat, int value) {
                pending.push_back({beat, control, {0xB0, id, byte(value)}});
            });
    }
    if (!track.bend.empty())
        sampleCurve(
            track.bend, bendStepBeats,
            [](double semitones) {
                return std::min(16383,
                                static_cast<int>(std::lround(8192 + semitones / bendRangeSemitones * 8192)));
            },
            [&](double beat, int value) {
                pending.push_back({beat, control, {0xE0, byte(value & 0x7F), byte(value >> 7)}});
            });
    std::stable_sort(pending.begin(), pending.end(), [](const Pending& a, const Pending& b) {
        return std::tie(a.beat, a.order) < std::tie(b.beat, b.order);
    });

    std::vector<MidiEvent> events;
    events.reserve(pending.size());
    for (const auto& event : pending)
        events.push_back({tempo.secondsAt(event.beat), event.data});
    return events;
}

double durationSeconds(const Score& score) {
    if (score.end && !score.loops())
        return score.end->seconds + score.tailSeconds;
    double beats = 0;
    for (const auto& track : score.tracks)
        for (const auto& note : track.notes)
            beats = std::max(beats, note.start + note.length);
    const double lastNote = score.tempo.secondsAt(beats);
    return std::max(lastNote, score.end ? score.end->seconds : 0) + score.tailSeconds;
}

std::string describe(const TempoSection& section) {
    std::array<char, 200> text{};
    std::snprintf(text.data(), text.size(),
                  "%g 拍目から %g 拍目: %.2f 秒 (tempo どおりなら %.2f 秒、%+.1f%%)", section.fromBeat,
                  section.toBeat, section.seconds, section.seconds / section.stretch,
                  (section.stretch - 1) * 100);
    return text.data();
}

std::vector<std::string> warningsFor(const Score& score) {
    std::vector<std::string> warnings;
    for (const auto& section : score.tempo.sections())
        if (std::abs(section.stretch - 1) > maxQuietStretch + 1e-9)
            warnings.push_back("sync: " + describe(section) +
                               "。10% を超えて伸縮しています。拍の数え間違いがないか確認してください");
    if (score.end && score.end->mode == Ending::Mode::natural) {
        const double end = durationSeconds(score);
        for (const auto& track : score.tracks) {
            const auto lost = std::count_if(track.notes.begin(), track.notes.end(), [&](const Note& note) {
                return score.tempo.secondsAt(note.start) >= end;
            });
            if (lost > 0)
                warnings.push_back(track.name + ": 曲の終わりより後に始まる " + std::to_string(lost) +
                                   " 個の音は鳴りません");
        }
    }
    if (score.loops() && score.master && score.master->mp3)
        warnings.push_back("master.mp3: MP3 は前後に無音が付くので、くり返すと継ぎ目が空きます。"
                           "くり返して使うには master.flac を使ってください");
    return warnings;
}

} // namespace pipopipo
