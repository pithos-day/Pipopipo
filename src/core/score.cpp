#include "core/score.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <optional>
#include <set>
#include <tuple>

#include <nlohmann/json.hpp>

namespace pipopipo {
namespace {

using Json = nlohmann::json;

constexpr double controlStepBeats = 1.0 / 24;

class Reader {
public:
    void fail(const std::string& path, const std::string& message) {
        errors += (errors.empty() ? "" : "\n") + path + ": " + message;
    }

    void throwIfFailed() const {
        if (!errors.empty())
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
        if (!points.is_array() || points.empty()) {
            reader.fail(controlPath, "[[拍, 値], ...] の形ではありません");
            continue;
        }
        auto& curve = track.controls[std::stoi(key)];
        for (std::size_t i = 0; i < points.size(); ++i) {
            const auto pointPath = at(controlPath, i);
            if (!points[i].is_array() || points[i].size() != 2) {
                reader.fail(pointPath, "[拍, 値] の形ではありません");
                continue;
            }
            const ControlPoint point{reader.number(points[i][0], at(pointPath, 0), 0, maxBeats),
                                     reader.number(points[i][1], at(pointPath, 1), 0, 127)};
            if (!curve.empty() && point.beat < curve.back().beat)
                reader.fail(pointPath, "拍が前の点より戻っています");
            curve.push_back(point);
        }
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
    if (!reader.object(json, path, {"name", "instrument", "gainDb", "pan", "reverb", "notes", "cc"}))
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
    return track;
}

double interpolate(const std::vector<ControlPoint>& curve, double beat) {
    const auto next =
        std::upper_bound(curve.begin(), curve.end(), beat,
                         [](double value, const ControlPoint& point) { return value < point.beat; });
    if (next == curve.begin())
        return curve.front().value;
    if (next == curve.end())
        return curve.back().value;
    const auto& previous = *(next - 1);
    return std::lerp(previous.value, next->value, (beat - previous.beat) / (next->beat - previous.beat));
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
    if (reader.object(json, "score", {"tempo", "tailSeconds", "reverbSeconds", "tracks"})) {
        score.tempo = reader.number(json, "tempo", "score", 120, 10, 400);
        score.tailSeconds = reader.number(json, "tailSeconds", "score", 3, 0, 60);
        score.reverbSeconds = reader.number(json, "reverbSeconds", "score", 2, 0.1, 20);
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

std::vector<MidiEvent> toMidiEvents(const Track& track, double tempo) {
    // 同じ時刻では、前の音を止める → CC → 次の音の順に送る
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
        int previous = -1;
        const auto add = [&](double beat) {
            const int value = static_cast<int>(std::lround(interpolate(curve, beat)));
            if (value != previous)
                pending.push_back({beat, control, {0xB0, byte(number), byte(value)}});
            previous = value;
        };
        // 最初の点より前から鳴る音にも、最初の値を効かせる
        add(0);
        const auto steps = static_cast<int>((curve.back().beat - curve.front().beat) / controlStepBeats);
        for (int i = 0; i <= steps; ++i)
            add(curve.front().beat + i * controlStepBeats);
        add(curve.back().beat);
    }
    std::stable_sort(pending.begin(), pending.end(), [](const Pending& a, const Pending& b) {
        return std::tie(a.beat, a.order) < std::tie(b.beat, b.order);
    });

    std::vector<MidiEvent> events;
    events.reserve(pending.size());
    for (const auto& event : pending)
        events.push_back({event.beat * 60 / tempo, event.data});
    return events;
}

double durationSeconds(const Score& score) {
    double beats = 0;
    for (const auto& track : score.tracks)
        for (const auto& note : track.notes)
            beats = std::max(beats, note.start + note.length);
    return beats * 60 / score.tempo + score.tailSeconds;
}

} // namespace pipopipo
