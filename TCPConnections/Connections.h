// Connections manages two collections of PeerConnection objects:
// handshakingPeerConnections stores connections that have not yet completed registration.
// peerConnections maps peerId -> PeerConnection for registered connections.
// When a PeerConnection is created, Connections stores it in handshakingPeerConnections
// to keep it alive while the handshake is being received.
// Once the handshake is validated, the PeerConnection registers itself with Connections,
// which removes it from handshakingPeerConnections and inserts it into peerConnections.
// This allows Connections to look up the correct PeerConnection when sending messages.
// If registration fails because the peerId is already registered, the connection
// terminates and is cleaned up instead of replacing the existing connection.
// When a connection disconnects, it is removed from peerConnections.

// Two ways for a PeerConnection to become usable:

// 1. Incoming connection (remote peer initiates):
// TCPServer::TCPServerListen() -> accept(socket)
// -> Connections::createAcceptedPeerConnection(socket)
// -> Create PeerConnection and store in handshakingPeerConnections
// -> PeerConnection::startConnection()
// -> Start connectionThread running receiveOnConnection()
// -> PeerConnection::receiveHandshake()
// -> Receive 32-byte handshake and extract remote peerId
// -> PeerState::validateHandshake(peerId, handshake)
// -> Connections::registerPeerConnection(peerId, shared_from_this())
// -> Move PeerConnection from handshakingPeerConnections to peerConnections
// -> PeerState::handleReceivedHandshake(peerId, handshake)
// -> PeerState constructs and sends handshake reply
// -> Connections::replyHandshake(peerId, reply)
// -> Lookup PeerConnection in peerConnections
// -> PeerConnection::sendHandshake(reply)
// -> receiveHandshake() returns true
// -> PeerConnection sets handshaking = false
// -> PeerState::onConnectionReady(peerId)
// -> Ready for normal message exchange
// -> receiveOnConnection() enters continuous receive loop
// -> Receive length-prefixed messages
// -> PeerState::handleReceivedMessage(peerId, message)

// 2. Outgoing connection (local peer initiates):
// PeerState constructs outgoing handshake
// -> Connections::sendHandshake(remotePeerId, handshake)
// -> Lookup remote host and port in Config
// -> socket() -> connect() to remote TCPServer
// -> Create PeerConnection and store in handshakingPeerConnections
// -> PeerConnection::sendHandshake(handshake)
// -> PeerConnection::startConnection()
// -> Start connectionThread running receiveOnConnection()
// -> PeerConnection::receiveHandshake()
// -> Receive 32-byte handshake reply and extract remote peerId
// -> PeerState::validateHandshake(peerId, handshake)
// -> Connections::registerPeerConnection(peerId, shared_from_this())
// -> Move PeerConnection from handshakingPeerConnections to peerConnections
// -> PeerState::handleReceivedHandshake(peerId, handshake)
// -> PeerState processes the received handshake reply
// -> receiveHandshake() returns true
// -> PeerConnection sets handshaking = false
// -> PeerState::onConnectionReady(peerId)
// -> Ready for normal message exchange
// -> receiveOnConnection() enters continuous receive loop
// -> Receive length-prefixed messages
// -> PeerState::handleReceivedMessage(peerId, message)

// Connection termination:
// receiveOnConnection() detects disconnection or a receive failure
// -> Set receiving = false
// -> Connections::removePeerConnection(peerId, *this)
// -> PeerState::onConnectionClosed(peerId)
// -> Receiving thread finishes
// -> PeerConnection is destroyed when no shared_ptr owners remain

// Handshake failure:
// receiveHandshake() returns false
// -> Connections::handshakeFailed(shared_from_this())
// -> Remove connection from handshakingPeerConnections if still present
// -> Receiving thread finishes
// -> PeerConnection is destroyed when no shared_ptr owners remain

#pragma once

#include "PeerConnection.h"
#include "TCPServer.h"
#include "config.h"
#include <vector>
#include <thread>
#include <cstdint>
#include <memory>
#include <mutex>
#include <unordered_map>

class PeerState;

class Connections {
private:
    std::vector<std::thread> peerThreads;
    uint16_t peerPort;
    TCPServer tcpServer;
    PeerState& peerState;
    const Config& config;

    std::unordered_map<uint32_t, std::shared_ptr<PeerConnection>> peerConnections;
    std::mutex connectionsMutex;
    std::vector<std::shared_ptr<PeerConnection>> handshakingPeerConnections;
    std::mutex handshakingMutex;
    bool shuttingDown = false;
    std::mutex shutDownMutex;

public:
    Connections(uint16_t port, PeerState& parentPeerState, const Config& cfg); // Starts TCPServer
    ~Connections();

    void createAcceptedPeerConnection(int clientFd); // For connecting to accepted sockets from TCPServer and then creating a peer connection
    bool registerPeerConnection(uint32_t peerId, std::shared_ptr<PeerConnection> peerConnection);
    bool sendMessage(uint32_t peerId, std::vector<uint8_t> message);
    void removePeerConnection(uint32_t peerId, PeerConnection& peerConnection);

    bool replyHandshake(uint32_t peerId, std::vector<uint8_t>& handshake);
    bool sendHandshake(uint32_t peerId, std::vector<uint8_t>& handshake);
    void handshakeFailed(std::shared_ptr<PeerConnection> peerConnection);

    inline bool startTCPServer() {
        return tcpServer.start();
    }
    inline auto getPieceSize() const {
        return config.PieceSize;
    }
    inline auto getNumPieces() const {
        return config.NumberPieces;
    }
};
