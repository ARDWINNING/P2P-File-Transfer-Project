#include "PeerState.h"
#include "BitField.h"

PeerState::PeerState(const Config& Cfg, Logger& Log, BitField Mine) 
    : cfg(Cfg), log(Log), mine(std::move(Mine)) {}

