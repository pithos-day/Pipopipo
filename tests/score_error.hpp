#pragma once

#include <string>
#include <string_view>

#include "core/score_reader.hpp"

// 譜面を読み込んだときのエラー文。間違いがなければ空
inline std::string scoreErrorOf(std::string_view json) {
    try {
        pipopipo::parseScore(json);
    } catch (const pipopipo::ScoreError& error) {
        return error.what();
    }
    return {};
}
