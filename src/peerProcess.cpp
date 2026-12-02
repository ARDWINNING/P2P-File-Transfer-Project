#include <string>
#include <vector>
#include <chrono>
#include <cstdint>
#include <iostream>
#include "peerProcess.h"
#include "BitField.h"
#include "fileManager.h"
#include "PeerState.h"
#include "Connections.h"
#include "threadPool.h"
#include "actions.h"
#include "timer.h"

// Objects are declared in the order from Architecture.txt. When the try block ends
// (normally or by exception) they are destroyed in reverse, which is the shutdown order:
// timer stops -> file writer drains (sending the last HAVEs) -> network shuts down and
// the pool joins -> logger flushes last.
int main(int argc, char* argv[]) {
    if(argc != 2){
        std::cerr << "Usage: ./peerProcess [peerID]\n";
        return 1;
    }
    try {
        Config configuration = Config::load(".", static_cast<uint32_t>(std::stoul(argv[1])));

        Logger loggingInstance(configuration.Self.PeerID, ".");
        SafeThread loggingThread([&]{ loggingInstance.run(); }, [&]{ loggingInstance.stop();});

        FileManager fileInstance(configuration.Self.PeerID, configuration.FileName,
            configuration.FileSize, configuration.PieceSize, configuration.Self.HasFile);

        BitField selfBitfield(configuration.NumberPieces, configuration.Self.HasFile);

        PeerState peerState(configuration, loggingInstance, std::move(selfBitfield));

        // One worker for the accept loop plus one per neighbour connection
        ThreadPool pool(configuration.Peers.size() + 1);

        Connections connections(configuration, peerState, fileInstance, loggingInstance, pool);

        // Runs after the file writer has drained, so the final HAVEs are sent before sockets close
        OnExit networkCleanup([&]{
            connections.shutdownAll();
            pool.join();
        });

        // Must be set before fileThread starts so the writer never sees it half-assigned
        fileInstance.setOnStored([&](const Job& J){
            connections.dispatch(peerState.onPieceStored(J.PeerID, J.Index));
        });
        SafeThread fileThread([&]{ fileInstance.run(); }, [&]{ fileInstance.stop(); });

        Timer timer(std::chrono::seconds(configuration.UnchokingInterval),
            std::chrono::seconds(configuration.OptimisticUnchokingInterval),
            [&]{ connections.dispatch(peerState.selectPreferred()); },
            [&]{ connections.dispatch(peerState.selectOptimistic()); });
        SafeThread timerThread([&]{ timer.run(); }, [&]{ timer.stop(); });

        // Blocks until every configured peer has the complete file
        peerState.waitUntilDone();
    } catch (const std::exception& e) {
        std::cerr << "peerProcess: " << e.what() << "\n";
        return 1;
    }

    return 0;
}
