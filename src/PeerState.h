#pragma once

#include "actions.h"
#include "BitField.h"
#include "config.h"
#include "logger.h"
#include <condition_variable>
#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <random>
#include <set>

struct neighbourState {
    BitField bitfield;
    bool connected = true;
    bool amChoking = true;
    bool amInterested = false;
    bool peerChoking = true;
    bool peerInterested = false;
    std::optional<uint32_t> pending;
    uint64_t bytesReceived = 0;
};

class PeerState {
public:
    PeerState(const Config& Cfg, Logger& Log, BitField Mine);

    Actions addNeighbour(uint32_t PeerID);
    Actions onBitfield(uint32_t PeerID, BitField Bits);
    Actions onHave(uint32_t PeerID, uint32_t Index);
    Actions onInterested(uint32_t PeerID);
    Actions onNotInterested(uint32_t PeerID);
    Actions onChoke(uint32_t PeerID);
    Actions onUnchoke(uint32_t PeerID);
    bool onRequest(uint32_t PeerID, uint32_t Index);
    Actions onPieceReceived(uint32_t PeerID, uint32_t Index, size_t Bytes);
    Actions onPieceStored(uint32_t PeerID, uint32_t Index);
    void onDisconnect(uint32_t PeerID);

    Actions selectPreferred();
    Actions selectOptimistic();

    bool allComplete() const;
    void waitUntilDone();

private:
    // Caller must hold mutex.
    bool requestNext(uint32_t PeerID, neighbourState& Neighbour, Actions& Out);
    bool allCompleteLocked() const;

    const Config& cfg;
    Logger& log;
    BitField mine;
    std::map<uint32_t, neighbourState> neighbours;
    std::set<uint32_t> requested;
    std::set<uint32_t> preferred;
    std::optional<uint32_t> optimistic;
    std::mt19937 rng{std::random_device{}()};
    mutable std::mutex mutex;
    std::condition_variable doneCv;
};
