#pragma once

#include <stdexcept>
#include <string_view>

#include "core/score.hpp"

namespace pipopipo {

// 見つかった問題を 1 行に 1 つずつ、すべて並べる。AI がまとめて直せるようにするため
class ScoreError : public std::runtime_error {
    using std::runtime_error::runtime_error;
};

Score parseScore(std::string_view json);

} // namespace pipopipo
