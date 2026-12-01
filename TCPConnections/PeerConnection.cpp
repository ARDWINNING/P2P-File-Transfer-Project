#include "PeerConnection.h"
#include "Connections.h"
#include "PeerState.h"
#include <sys/types.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <array>
#include <cstring>
#include <vector>
#include <cerrno>
#include <algorithm>
#include <mutex>

PeerConnection::PeerConnection(
        int clientFd, PeerState& parentPeerState, Connections& parentConnections) 
        : connectedSocket(clientFd), peerState(parentPeerState), connections(parentConnections
    ) {
}

bool PeerConnection::sendHandshake(std::vector<uint8_t>& handshake) {
    if (handshake.size() != 32) {
        return false;
    }

    std::lock_guard<std::mutex> lock(sendMutex);
    return sendData(handshake.data(), handshake.size());
}

void PeerConnection::startConnection() {
    connectionThread = std::thread(&PeerConnection::receiveOnConnection, shared_from_this());
}

bool PeerConnection::receiveHandshake() {
    std::array<uint8_t, 32> handshake{};
    ssize_t bytes = recv(connectedSocket, handshake.data(), handshake.size(), MSG_WAITALL);

    if (bytes != 32) {
        return false;
    }

    uint32_t peerId;
    std::memcpy(&peerId, handshake.data() + 28, sizeof(peerId));
    connectedPeerId = ntohl(peerId);
    std::vector<uint8_t> message(handshake.begin(), handshake.end());

    if (!peerState.validateHandshake(connectedPeerId, message)) {
        return false;
    }

    if (!connections.registerPeerConnection(connectedPeerId, shared_from_this())) {
        return false;
    }


    if (!peerState.handleReceivedHandshake(connectedPeerId, message)) {
        connections.removePeerConnection(connectedPeerId, *this);
        return false;
    }

    return true;
}

void PeerConnection::receiveOnConnection() {
    if (!receiveHandshake()) {
        connections.handshakeFailed(shared_from_this());
        return;
    }

    handshaking.store(false);
    peerState.onConnectionReady(connectedPeerId);
    while (receiving.load()) {
        uint32_t networkLength;
        ssize_t bytes = recv(connectedSocket, &networkLength, sizeof(networkLength), MSG_WAITALL);

        if (bytes != sizeof(networkLength)) {
            // Peer is disconnected
            break;
        }

        uint32_t messageLength = ntohl(networkLength);
        size_t maxMessageLength = std::max<size_t>(5 + connections.getPieceSize(), 1 + (connections.getNumPieces() + 7) / 8);

        if (messageLength < 1 || messageLength > maxMessageLength) {
            break;
        }

        std::vector<uint8_t> message(sizeof(networkLength) + messageLength);
        std::memcpy(message.data(), &networkLength, sizeof(networkLength));
        bytes = recv(connectedSocket, message.data() + sizeof(networkLength), messageLength, MSG_WAITALL);

        if (bytes != static_cast<ssize_t>(messageLength)) {
            break;
        }

        peerState.handleReceivedMessage(connectedPeerId, message);
    }

    receiving.store(false);
    connections.removePeerConnection(connectedPeerId, *this);
    peerState.onConnectionClosed(connectedPeerId);
}

bool PeerConnection::sendMessage(const std::vector<uint8_t>& message) {
    std::lock_guard<std::mutex> lock(sendMutex);
    if (handshaking.load() || !receiving.load()) {
        return false;
    }

    if (!sendData(message.data(), message.size())) {
        receiving.store(false);
        shutdown(connectedSocket, SHUT_RDWR);
        return false;
    }

    return true;
}

bool PeerConnection::sendData(const void* data, size_t length) {
    const uint8_t* bytes = static_cast<const uint8_t*>(data);
    size_t totalSent = 0;

    while (totalSent < length) {
        ssize_t sent = send(connectedSocket, bytes + totalSent, length - totalSent, MSG_NOSIGNAL);

        if (sent > 0) {
            totalSent += sent;
        } else if (sent < 0 && errno == EINTR) {
            continue;
        } else {
            return false;
        }
    }

    return true;
}

void PeerConnection::stop() {
    receiving.store(false);
    shutdown(connectedSocket, SHUT_RDWR);

    if (connectionThread.joinable()) {
        if (connectionThread.get_id() == std::this_thread::get_id()) {
            connectionThread.detach();
        } else {
            connectionThread.join();
        }
    }
}

PeerConnection::~PeerConnection() {
    stop();

    if (!handshaking.load()) {
        connections.removePeerConnection(connectedPeerId, *this);
    }
    close(connectedSocket);
}
