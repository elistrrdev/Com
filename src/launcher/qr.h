#pragma once

namespace qr {

struct Code {
    int size = 0;
    std::vector<uint8_t> modules;

    bool dark(int row, int col) const { return modules[static_cast<size_t>(row * size + col)] != 0; }
};

std::optional<Code> encode(std::string_view text);

}