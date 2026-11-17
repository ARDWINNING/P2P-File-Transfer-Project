#pragma once

#include <cstdint>
#include <atomic>
#include <mutex>
#include <thread>
#include <memory>
#include <vector>

class PeerState;
class Connections;

class PeerConnection : public std::enable_shared_from_this<PeerConnection> {
private:
    bool sendData(const void* data, size_t length);
    bool receiveHandshake();

    int connectedSocket;
    uint32_t connectedPeerId;
    PeerState& peerState;
    Connections& connections;
    std::thread connectionThread;
    std::mutex sendMutex;
    std::atomic<bool> receiving{true};
    std::atomic<bool> handshaking{true};

public:
    PeerConnection(int clientFd, PeerState& parentPeerState, Connections& parentConnections);
    ~PeerConnection();

    void startConnection();
    void receiveOnConnection();
    bool sendMessage(const std::vector<uint8_t>& message);
    bool sendHandshake(std::vector<uint8_t>& handshake);
    void stop();

    inline bool isHandshaking() {return handshaking.load();};
};
