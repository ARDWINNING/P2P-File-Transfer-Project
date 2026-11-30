#pragma once

#include <mutex>
#include <queue>
#include <vector>
#include <string>
#include <cstdint>
#include <cstddef>
#include <fstream>
#include <functional>
#include <condition_variable>

struct Job {
    uint32_t Index;
    std::vector<uint8_t> Data;
    uint32_t PeerID;   // who sent it (for the DownloadedPiece log)
};

class FileManager {
public:
    FileManager(uint32_t SelfID, const std::string& FileName, size_t FileSize,
        size_t PieceSize, bool HasFile, const std::string& RootDir = ".");
    ~FileManager(); // drains remaining jobs to disk

    void queueData(uint32_t Index, std::vector<uint8_t> Data, uint32_t PeerID);
    void setOnStored(std::function<void(const Job&)> Callback);
    void run();
    void stop();

    std::vector<uint8_t> readPiece(uint32_t Index);
    size_t getPieceCount() const;
    size_t getPieceSize(uint32_t Index) const;

private:
    void writePiece(const Job& J);
    std::function<void(const Job&)> OnStored;

    std::string FilePath;
    size_t FileSize;
    size_t PieceSize;
    std::fstream File;
    std::queue<Job> Queue;
    std::mutex Mutex;
    std::mutex FileMutex;
    std::condition_variable Ready;
    bool Stopping = false;
};
