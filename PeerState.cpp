#include "PeerState.h"

PeerState::PeerState(uint16_t port, const Config& cfg) : connections(port, *this, cfg) {
    // Start as soon as peer state is ready
    if (!connections.startTCPServer()) {
        throw std::runtime_error("Failed to start TCP server");
    }
}

bool PeerState::handleReceivedHandshake(uint32_t peerId, std::vector<uint8_t>& handshake) {
    // Must return false if the handshake is invalid
    return true;
}
