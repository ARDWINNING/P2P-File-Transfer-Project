#pragma once

#include "Connections.h"
#include <netinet/in.h>
#include <vector>
#include <stdexcept>

class PeerState {
private:
    Connections connections;

public:
    PeerState(uint16_t localPort, const Config& cfg);

    void handleReceivedMessage(uint32_t peerId, std::vector<uint8_t>& message);
    bool handleReceivedHandshake(uint32_t peerId, std::vector<uint8_t>& handshake);
    bool validateHandshake(uint32_t peerId, const std::vector<uint8_t>& handshake);
    void onConnectionReady(uint32_t peerId);
    void onConnectionClosed(uint32_t peerId);
};
