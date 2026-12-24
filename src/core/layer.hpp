#pragma once

#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "core/score.hpp"

namespace pipopipo {

// 1 つの楽器の中で、別々にベンドする音を同時に鳴らせる数
inline constexpr std::size_t maxBendLayers = 4;

// 1 つの声部を、裏で分けて鳴らすときの 1 つぶん。音源 1 つに対応する
struct Layer {
    std::string instrument;
    std::vector<Note> notes;
    std::map<int, Curve> controls;
    std::vector<Curve> bends; // 続けて送る折れ線。前の折れ線は、次の折れ線の頭で終わる
};

// 音ごとのベンドがない音は、楽器ごとに 1 つにまとめる。同じ高さの録音を順に回す仕組みは音源ごとに数えるため。
// ベンドする音は、前の音の余韻を曲げないよう、余韻が消えた音源を選んで割り当てる
std::vector<Layer> splitLayers(const Track& track, const TempoMap& tempo);

// 別々にベンドする音が同時に鳴りすぎて、分けきれない拍
std::optional<double> findCrowdedBend(const Track& track, const TempoMap& tempo);

// トラックと音のベンドを足した折れ線。音の頭から untilBeat まで
Curve totalBend(const Track& track, const Note& note, double untilBeat);

} // namespace pipopipo
