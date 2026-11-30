#pragma once

#include "BitField.h"
#include "fileManager.h"
#include "config.h"

struct neighbourState {
    uint32_t ID;
    BitField bitfield;
    bool beingChoked = true;
    bool peerChoking = true;
    bool interested = false;
    bool peerInterested = false;
    uint32_t pendingPieces = 0;
    uint32_t bytesRecieved = 0;
    uint32_t connected = true;
};
