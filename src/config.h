#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct PeerInfo {
    uint32_t PeerID = 0;
    std::string HostName;
    uint16_t Port = 0;
    bool HasFile = false;
    bool Dial = false;     // true = listed before me in PeerInfo.cfg -> I connect(); false = listed after -> I accept()
};

struct Config {
    uint32_t NumberPreferred = 0;              // k
    uint32_t UnchokingInterval = 0;            // p (seconds)
    uint32_t OptimisticUnchokingInterval = 0;  // m (seconds)
    std::string FileName;
    uint64_t FileSize = 0;
    uint32_t PieceSize = 0;
    uint32_t NumberPieces = 0;                 // computed: ceil(FileSize / PieceSize)
    PeerInfo Self;                             // this process's own entry (not in Peers)
    std::vector<PeerInfo> Peers;               // neighbours only, in PeerInfo.cfg order

    // Reads Common.cfg and PeerInfo.cfg from Dir. SelfID is removed from Peers
    // and stored in Self. Throws if SelfID is missing or listed more than once.
    static Config load(const std::string& Dir, uint32_t SelfID);
    // Searches neighbours only; nullptr if no neighbour has this ID (including SelfID).
    const PeerInfo* findPeer(uint32_t PeerID) const;
};
