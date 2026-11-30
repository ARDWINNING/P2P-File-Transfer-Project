#include <string>
#include <vector>
#include <cstdint>
#include <iostream>
#include "peerProcess.h"
#include "fileManager.h"
// #include "peer" need peer state class

SafeThread::SafeThread(std::function<void()> Start, std::function<void()> Stop){
    haltingFunction = std::move(Stop);
    thread = std::thread(std::move(Start));
}

SafeThread::~SafeThread() {
    if (thread.joinable()) {
        if (haltingFunction) haltingFunction();
        thread.join();
    }
}

// True only once every peer (including this one) has the complete file.
// TODO: check each peer's BitField::isComplete() once peer state exists.
bool check_all_complete() {
    return false;
}

int main(int argc, char* argv[]) {
    if(argc != 2){
        std::cerr << "Usage: ./peerProcess [peerID]\n";
        return 1;
    }
    Config configuration;
    try {
        configuration = Config::load(".", static_cast<uint32_t>(std::stoul(argv[1])));
    } catch (const std::exception& e) {
        std::cerr << "Startup failed: " << e.what() << '\n';
        return 1;
    }
    
    Logger loggingInstance = Logger(configuration.Self.PeerID, ".");

    SafeThread loggingThread([&]{ loggingInstance.run(); }, [&]{ loggingInstance.stop();});
    
    FileManager fileInstance(configuration.Self.PeerID, configuration.FileName, 
        configuration.FileSize, configuration.PieceSize, configuration.Self.HasFile);

    SafeThread fileThread([&]{ fileInstance.run(); }, [&]{ fileInstance.stop(); });

    return 0;
}
