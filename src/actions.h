#pragma once

#include <cstdint>
#include <vector>

struct Action {
    uint32_t PeerID;
    std::vector<uint8_t> Frame;
};

using Actions = std::vector<Action>;
