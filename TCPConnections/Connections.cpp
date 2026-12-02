#include "Connections.h"
#include <netdb.h>
#include <unistd.h>
#include <stdexcept>
#include <string>
#include <algorithm>

Connections::Connections(const Config& Cfg, PeerState& State, FileManager& Files, Logger& Log, ThreadPool& Pool)
    : cfg(Cfg), state(State), files(Files), log(Log), pool(Pool), tcpServer(cfg.Self.Port, this) {}

void Connections::createAcceptedPeerConnection(int clientFd) {
    std::shared_ptr<PeerConnection> peerConnection;

    {    
        std::lock_guard<std::mutex> lock(handshakingMutex);
        
        peerConnection = std::make_shared<PeerConnection>(clientFd, state, *this);
        handshakingPeerConnections.emplace_back(peerConnection);
    }

    peerConnection->startConnection();
}

bool Connections::registerPeerConnection(uint32_t peerId, std::shared_ptr<PeerConnection> peerConnection) {
        std::lock_guard<std::mutex> shutDownLock(shutDownMutex);
    if (shuttingDown) {
        return false;
    }

    {
        std::lock_guard<std::mutex> lock(handshakingMutex);
        handshakingPeerConnections.erase(
            std::remove(handshakingPeerConnections.begin(), handshakingPeerConnections.end(), peerConnection),
        handshakingPeerConnections.end());
    }

    std::lock_guard<std::mutex> lock(connectionsMutex);
    return peerConnections.emplace(peerId, peerConnection).second;
}

void Connections::removePeerConnection(uint32_t peerId, PeerConnection& peerConnection) {
    std::lock_guard<std::mutex> lock(connectionsMutex);

    auto value = peerConnections.find(peerId);
    if (value != peerConnections.end() && value->second.get() == &peerConnection) {
        peerConnections.erase(value);
    }
}

void Connections::handshakeFailed(std::shared_ptr<PeerConnection> peerConnection) {
    {
        std::lock_guard<std::mutex> lock(handshakingMutex);
        handshakingPeerConnections.erase(
            std::remove(handshakingPeerConnections.begin(), handshakingPeerConnections.end(), peerConnection),
        handshakingPeerConnections.end());
    }
}

bool Connections::replyHandshake(uint32_t peerId, std::vector<uint8_t>& handshake) {
    if (handshake.size() != 32) {
        return false;
    }

    std::shared_ptr<PeerConnection> peerConnection = nullptr;

    {
        std::lock_guard<std::mutex> lock(connectionsMutex);
        
        auto value = peerConnections.find(peerId);
        if (value != peerConnections.end() && value->second != nullptr) {
            peerConnection = value->second;
        }
    }

    if (!peerConnection) {
        return false;
    }

    return peerConnection->sendHandshake(handshake);
}

bool Connections::sendHandshake(uint32_t peerId, std::vector<uint8_t>& handshake) {
    if (handshake.size() != 32) {
        return false;
    }

    const PeerInfo* peerInfo = cfg.findPeer(peerId);
    std::string hostname = peerInfo->HostName;
    uint16_t port = peerInfo->Port;
    std::string portString = std::to_string(port);
    addrinfo* results = nullptr;

    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;

    if (getaddrinfo(hostname.c_str(), portString.c_str(), &hints, &results) != 0) {
        return false;
    }

    int peerSocket = -1;

    for (addrinfo* addr = results; addr != nullptr; addr = addr->ai_next) {
        peerSocket = socket(addr->ai_family, addr->ai_socktype, addr->ai_protocol);

        if (peerSocket < 0) {
            continue;
        }

        if (connect(peerSocket, addr->ai_addr, addr->ai_addrlen) == 0) {
            break;
        }

        close(peerSocket);
        peerSocket = -1;
    }

    freeaddrinfo(results);
    if (peerSocket == -1) {
        return false;
    }

    std::shared_ptr<PeerConnection> peerConnection  = std::make_shared<PeerConnection>(peerSocket, state, *this);
    
    {
        std::lock_guard<std::mutex> shutdownLock(shutDownMutex);

        if (shuttingDown) {
            return false;
        }

        {
            std::lock_guard<std::mutex> lock(handshakingMutex);
            handshakingPeerConnections.emplace_back(peerConnection);
        }

        if (peerConnection->sendHandshake(handshake)) {
            peerConnection->startConnection();
            return true;
        }
    }
    

    {
        std::lock_guard<std::mutex> lock(handshakingMutex);
        handshakingPeerConnections.erase(
            std::remove(handshakingPeerConnections.begin(), handshakingPeerConnections.end(), peerConnection),
            handshakingPeerConnections.end()
        );
    }

    peerConnection.reset();
    return false;
}

bool Connections::sendMessage(uint32_t peerId, std::vector<uint8_t> message) {
    std::shared_ptr<PeerConnection> peerConnection = nullptr;

    {
        std::lock_guard<std::mutex> lock(connectionsMutex);
        
        auto value = peerConnections.find(peerId);
        if (value != peerConnections.end() && value->second != nullptr) {
            peerConnection = value->second;
        }
    }

    if (peerConnection && !peerConnection->isHandshaking() && peerConnection->sendMessage(message)) {
        return true;
    }

    return false;
}

Connections::~Connections() {
    tcpServer.stop();

    
    std::vector<std::shared_ptr<PeerConnection>> localHandshaking;
    std::unordered_map<uint32_t, std::shared_ptr<PeerConnection>> localConnections;
    {
        std::lock_guard<std::mutex> lock(shutDownMutex);
        shuttingDown = true;

        {
            std::lock_guard<std::mutex> lock(handshakingMutex);
            localHandshaking = std::move(handshakingPeerConnections);
            handshakingPeerConnections.clear();  
        } {
            std::lock_guard<std::mutex> lock(connectionsMutex);
            localConnections = std::move(peerConnections);
            peerConnections.clear();
        }
    }

    for (auto& conn : localHandshaking) {
        if (conn) {
            conn->stop();
        }
    }
    for (auto& [peerId, conn] : localConnections) {
        if (conn) {
            conn->stop();
        }
    }
}
