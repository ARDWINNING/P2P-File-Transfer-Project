#include "PeerState.h"
#include "BitField.h"
#include "Message.h"
#include <algorithm>

namespace {

// True when Theirs holds at least one piece Mine lacks.
bool hasInteresting(const BitField& Mine, const BitField& Theirs) {
    return !Mine.missingFrom(Theirs).empty();
}

}

PeerState::PeerState(const Config& Cfg, Logger& Log, BitField Mine) 
    : cfg(Cfg), log(Log), mine(std::move(Mine)) {}

// Called once per connection, right after the handshake. Returns our bitfield
// for the new neighbour, or nothing when we hold no pieces (the spec lets a
// peer with no pieces skip the bitfield message).
Actions PeerState::addNeighbour(uint32_t PeerID) {
    std::lock_guard<std::mutex> lock(mutex);

    neighbours.insert_or_assign(PeerID, neighbourState{BitField(mine.getPieceCount())});

    if (mine.count() == 0) {
        return {};
    }

    Actions out;
    out.push_back({PeerID, encodeBitfield(mine)});
    return out;
}

// Record what the neighbour has, then answer interested or not interested.
Actions PeerState::onBitfield(uint32_t PeerID, BitField Bits) {
    std::lock_guard<std::mutex> lock(mutex);

    auto it = neighbours.find(PeerID);
    if (it == neighbours.end()) {
        return {};
    }
    neighbourState& n = it->second;

    n.bitfield = std::move(Bits);
    n.amInterested = hasInteresting(mine, n.bitfield);
    doneCv.notify_all();

    Actions out;
    out.push_back({PeerID, n.amInterested ? encodeInterested() : encodeNotInterested()});
    return out;
}

// The neighbour gained one piece. Send interested only when that piece is the
// first thing it has that we want; if we were already interested, stay quiet.
// If the neighbour is already unchoking us and we have nothing outstanding
// with it, request right away: no unchoke will arrive to prompt one.
Actions PeerState::onHave(uint32_t PeerID, uint32_t Index) {
    std::lock_guard<std::mutex> lock(mutex);

    auto it = neighbours.find(PeerID);
    if (it == neighbours.end() || Index >= mine.getPieceCount()) {
        return {};
    }
    neighbourState& n = it->second;

    log.logReceivedHave(PeerID, Index);
    n.bitfield.setPiece(Index);
    doneCv.notify_all();

    Actions out;
    if (!n.amInterested && !mine.hasPiece(Index)) {
        n.amInterested = true;
        out.push_back({PeerID, encodeInterested()});
    }
    if (!n.peerChoking && !n.pending) {
        requestNext(PeerID, n, out);
    }
    return out;
}

// The neighbour wants pieces from us. Nothing is sent back: selectPreferred and
// selectOptimistic read peerInterested on their next tick and decide who to unchoke.
Actions PeerState::onInterested(uint32_t PeerID) {
    std::lock_guard<std::mutex> lock(mutex);

    auto it = neighbours.find(PeerID);
    if (it == neighbours.end()) {
        return {};
    }

    log.logReceivedInterested(PeerID);
    it->second.peerInterested = true;
    return {};
}

// The neighbour no longer wants anything from us. It stays unchoked until the
// next selection tick drops it.
Actions PeerState::onNotInterested(uint32_t PeerID) {
    std::lock_guard<std::mutex> lock(mutex);

    auto it = neighbours.find(PeerID);
    if (it == neighbours.end()) {
        return {};
    }

    log.logReceivedNotInterested(PeerID);
    it->second.peerInterested = false;
    return {};
}

// Ask the neighbour for a random piece it has that we neither hold nor have
// already asked anyone for. Returns false when there is nothing to ask for.
bool PeerState::requestNext(uint32_t PeerID, neighbourState& Neighbour, Actions& Out) {
    std::vector<uint32_t> candidates;
    for (std::size_t piece : mine.missingFrom(Neighbour.bitfield)) {
        if (!requested.contains(static_cast<uint32_t>(piece))) {
            candidates.push_back(static_cast<uint32_t>(piece));
        }
    }
    if (candidates.empty()) {
        return false;
    }

    std::uniform_int_distribution<std::size_t> pick(0, candidates.size() - 1);
    uint32_t index = candidates[pick(rng)];

    Neighbour.pending = index;
    requested.insert(index);
    Out.push_back({PeerID, encodeRequest(index)});
    return true;
}

// The neighbour stopped serving us. Release the piece we were waiting on, then
// offer it to any neighbour that is unchoking us with nothing outstanding.
Actions PeerState::onChoke(uint32_t PeerID) {
    std::lock_guard<std::mutex> lock(mutex);

    auto it = neighbours.find(PeerID);
    if (it == neighbours.end()) {
        return {};
    }
    neighbourState& n = it->second;

    log.logChokedBy(PeerID);
    n.peerChoking = true;

    Actions out;
    if (n.pending) {
        requested.erase(*n.pending);
        n.pending.reset();

        for (auto& [id, other] : neighbours) {
            if (other.connected && !other.peerChoking && !other.pending) {
                requestNext(id, other, out);
            }
        }
    }
    return out;
}

// The neighbour will serve us now. Request one piece, unless a request to it
// is already outstanding.
Actions PeerState::onUnchoke(uint32_t PeerID) {
    std::lock_guard<std::mutex> lock(mutex);

    auto it = neighbours.find(PeerID);
    if (it == neighbours.end()) {
        return {};
    }
    neighbourState& n = it->second;

    log.logUnchokedBy(PeerID);
    n.peerChoking = false;

    Actions out;
    if (!n.pending) {
        requestNext(PeerID, n, out);
    }
    return out;
}

// May the neighbour have this piece? Only when we are not choking it and the
// piece is already on disk. The caller reads and sends the piece itself, after
// this returns and the lock is released.
bool PeerState::onRequest(uint32_t PeerID, uint32_t Index) {
    std::lock_guard<std::mutex> lock(mutex);

    auto it = neighbours.find(PeerID);
    if (it == neighbours.end() || Index >= mine.getPieceCount()) {
        return false;
    }

    return !it->second.amChoking && mine.hasPiece(Index);
}

// Piece data arrived and is about to be queued for the file writer. Credit the
// sender, then ask it for another piece if it is still serving us. `mine` is
// not touched here: the piece only counts as ours once onPieceStored runs.
Actions PeerState::onPieceReceived(uint32_t PeerID, uint32_t Index, size_t Bytes) {
    std::lock_guard<std::mutex> lock(mutex);

    auto it = neighbours.find(PeerID);
    if (it == neighbours.end() || Index >= mine.getPieceCount()) {
        return {};
    }
    neighbourState& n = it->second;

    n.bytesReceived += Bytes;
    if (n.pending == Index) {
        n.pending.reset();
    }

    // Keep the piece reserved until it is on disk. Normally it is already in
    // `requested`; it is missing only when a choke released it before the
    // piece arrived.
    if (!mine.hasPiece(Index)) {
        requested.insert(Index);
    }

    Actions out;
    if (!n.peerChoking && !n.pending) {
        requestNext(PeerID, n, out);
    }
    return out;
}

// The file writer has the piece on disk. Now it is ours: announce it to every
// neighbour and tell any neighbour with nothing left for us that we are no
// longer interested. A second copy of a piece we already hold is ignored.
Actions PeerState::onPieceStored(uint32_t PeerID, uint32_t Index) {
    std::lock_guard<std::mutex> lock(mutex);

    if (Index >= mine.getPieceCount() || mine.hasPiece(Index)) {
        return {};
    }

    mine.setPiece(Index);
    requested.erase(Index);
    doneCv.notify_all();

    log.logDownloadedPiece(PeerID, Index, static_cast<uint32_t>(mine.count()));
    if (mine.isComplete()) {
        log.logDownloadComplete();
    }

    Actions out;
    for (auto& [id, n] : neighbours) {
        if (!n.connected) {
            continue;
        }

        out.push_back({id, encodeHave(Index)});
        if (n.amInterested && !hasInteresting(mine, n.bitfield)) {
            n.amInterested = false;
            out.push_back({id, encodeNotInterested()});
        }
    }
    return out;
}

// The connection to this neighbour is gone. Free the piece we were waiting on
// from it and stop treating it as unchoked. Its entry and bitfield are kept.
// Pieces it already delivered that are still in the write queue stay in
// `requested`; the file writer finishes them.
void PeerState::onDisconnect(uint32_t PeerID) {
    std::lock_guard<std::mutex> lock(mutex);

    auto it = neighbours.find(PeerID);
    if (it == neighbours.end()) {
        return;
    }
    neighbourState& n = it->second;

    if (n.pending) {
        requested.erase(*n.pending);
        n.pending.reset();
    }

    n.connected = false;
    n.amChoking = true;
    preferred.erase(PeerID);
    if (optimistic == PeerID) {
        optimistic.reset();
    }
    doneCv.notify_all();
}

// Timer tick, every p seconds. Pick the k interested neighbours that sent us
// the most bytes since the last tick (at random once we hold the whole file),
// unchoke the newly chosen, and choke those dropped, except the optimistic one.
Actions PeerState::selectPreferred() {
    std::lock_guard<std::mutex> lock(mutex);

    std::vector<uint32_t> candidates;
    for (const auto& [id, n] : neighbours) {
        if (n.connected && n.peerInterested) {
            candidates.push_back(id);
        }
    }

    // The shuffle makes the pick random when we are complete, and breaks ties
    // at random otherwise: stable_sort keeps equal rates in shuffled order.
    std::shuffle(candidates.begin(), candidates.end(), rng);
    if (!mine.isComplete()) {
        std::stable_sort(candidates.begin(), candidates.end(), [this](uint32_t a, uint32_t b) {
            return neighbours.at(a).bytesReceived > neighbours.at(b).bytesReceived;
        });
    }
    if (candidates.size() > cfg.NumberPreferred) {
        candidates.resize(cfg.NumberPreferred);
    }
    std::set<uint32_t> selected(candidates.begin(), candidates.end());

    Actions out;
    for (auto& [id, n] : neighbours) {
        n.bytesReceived = 0; // the next tick measures a fresh interval
        if (!n.connected) {
            continue;
        }

        bool unchoked = selected.contains(id) || optimistic == id;
        if (unchoked && n.amChoking) {
            n.amChoking = false;
            out.push_back({id, encodeUnchoke()});
        } else if (!unchoked && !n.amChoking) {
            n.amChoking = true;
            out.push_back({id, encodeChoke()});
        }
    }

    if (selected != preferred) {
        preferred = std::move(selected);
        std::vector<uint32_t> ids(preferred.begin(), preferred.end());
        log.logPreferredNeighbors(ids);
    }
    return out;
}

// Timer tick, every m seconds. Give the optimistic slot to one random neighbour
// that is interested and currently choked. The previous holder is choked unless
// it is also preferred. With no candidate, the current holder keeps the slot.
Actions PeerState::selectOptimistic() {
    std::lock_guard<std::mutex> lock(mutex);

    std::vector<uint32_t> candidates;
    for (const auto& [id, n] : neighbours) {
        if (n.connected && n.amChoking && n.peerInterested) {
            candidates.push_back(id);
        }
    }
    if (candidates.empty()) {
        return {};
    }

    std::uniform_int_distribution<std::size_t> pick(0, candidates.size() - 1);
    uint32_t next = candidates[pick(rng)];

    Actions out;
    if (optimistic && !preferred.contains(*optimistic)) {
        neighbours.at(*optimistic).amChoking = true;
        out.push_back({*optimistic, encodeChoke()});
    }

    optimistic = next;
    neighbours.at(next).amChoking = false;
    out.push_back({next, encodeUnchoke()});
    log.logOptimisticUnchoke(next);
    return out;
}

// True once we hold the whole file and every peer in the config has either
// shown a complete bitfield or disconnected. A peer that never connected has
// no entry yet, so it keeps this false.
bool PeerState::allCompleteLocked() const {
    if (!mine.isComplete()) {
        return false;
    }

    for (const PeerInfo& peer : cfg.Peers) {
        auto it = neighbours.find(peer.PeerID);
        if (it == neighbours.end()) {
            return false;
        }
        if (it->second.connected && !it->second.bitfield.isComplete()) {
            return false;
        }
    }
    return true;
}

bool PeerState::allComplete() const {
    std::lock_guard<std::mutex> lock(mutex);
    return allCompleteLocked();
}

// Blocks the calling thread until allComplete() holds. It is woken by the
// notify_all() in onBitfield, onHave, onPieceStored and onDisconnect, the only
// places that can change the answer.
void PeerState::waitUntilDone() {
    std::unique_lock<std::mutex> lock(mutex);
    doneCv.wait(lock, [this] { return allCompleteLocked(); });
}
