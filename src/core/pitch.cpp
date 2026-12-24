#include "core/pitch.hpp"

#include <array>
#include <cstddef>

namespace pipopipo {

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

std::string pitchName(int pitch) {
    constexpr std::array names{"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    return names[static_cast<std::size_t>(pitch % 12)] + std::to_string(pitch / 12 - 1);
}

} // namespace pipopipo
