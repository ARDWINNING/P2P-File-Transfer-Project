#include "fileManager.h"
#include <exception>
#include <fstream>
#include <ios>
#include <iostream>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <filesystem>

FileManager::FileManager(uint32_t SelfID, const std::string& FileName, size_t FileSize,
    size_t PieceSize, bool HasFile, const std::string& RootDir) 
    : FileSize(FileSize), PieceSize(PieceSize) {
    if(PieceSize == 0) {
        throw std::runtime_error("Piece size is zero");
    }
    std::string Dir = RootDir + "/peer_" + std::to_string(SelfID);
    std::filesystem::create_directories(Dir);
    FilePath = Dir + "/" + FileName;

    if(HasFile){
        if(!std::filesystem::exists(FilePath)) {
            throw std::runtime_error("Source file does not exist: " + FilePath);
        }
        if(std::filesystem::file_size(FilePath) != FileSize) {
            throw std::runtime_error("Source file has wrong size: " + FilePath);
        }
    } else {
        std::ofstream Create(FilePath, std::ios::binary);
        if(!Create) {
            throw std::runtime_error("Failed to create file: " + FilePath);
        }
        Create.close();
        std::filesystem::resize_file(FilePath, FileSize);
    }
    File.open(FilePath, std::ios::in | std::ios::out | std::ios::binary );
    if(!File) {
        throw std::runtime_error("Resizing failed with file: " + FilePath);
    }
}

FileManager::~FileManager() {
    while (!Queue.empty()) {
        try {
            writePiece(Queue.front());
        } catch (const std::exception& e) {
            std::cerr << "FileManager: " << e.what() << "\n";
        }
        Queue.pop();
    }
    File.flush();
}



size_t FileManager::getPieceCount() const {
    if (FileSize == 0) {
        return 0;
    }

    return 1 + (FileSize - 1) / PieceSize;
}

size_t FileManager::getPieceSize(uint32_t Index) const {
    size_t pieceCount = getPieceCount();

    if (Index >= pieceCount) {
        throw std::runtime_error("Invalid piece index: " + std::to_string(Index));
    }

    if (Index == pieceCount - 1) {
        return FileSize - (PieceSize * Index);
    }

    return PieceSize;
}

void FileManager::queueData(uint32_t Index, std::vector<uint8_t> Data, uint32_t PeerID) {
    {
        std::lock_guard<std::mutex> lock(Mutex);
        Queue.push(Job{Index, std::move(Data), PeerID});
    }
    Ready.notify_one();
}

void FileManager::setOnStored(std::function<void(const Job&)> Callback) {
        OnStored = std::move(Callback);
}

void FileManager::writePiece(const Job& J) {
    if (J.Data.size() != getPieceSize(J.Index)) {
        throw std::runtime_error("Piece size & data size do not match: " + std::to_string(J.Index));
    }

    std::lock_guard<std::mutex> lock(FileMutex);
    File.seekp(static_cast<std::streamoff>(J.Index) * PieceSize, std::ios::beg);
    File.write(reinterpret_cast<const char*>(J.Data.data()), J.Data.size());
    if (!File) {
        File.clear();
        throw std::runtime_error("Failed to write piece: " + std::to_string(J.Index));
    }
}

void FileManager::run() {
    std::unique_lock<std::mutex> lock(Mutex);

    while(true){
        Ready.wait(lock, [this] { return !Queue.empty() || Stopping; });
        
        if(Queue.empty() && Stopping) {
            break;
        }

        std::queue<Job> batch;
        std::swap(batch, Queue);
        
        lock.unlock();

        while (!batch.empty()) {
            try {
                writePiece(batch.front());
                if (OnStored) {
                    OnStored(batch.front());
                }
            } catch (const std::exception& e) {
                std::cerr << "FileManager: " << e.what() << "\n";
            }
            batch.pop();
        }

        {
            std::unique_lock<std::mutex> fileLock(FileMutex);
            File.flush();
        }
        lock.lock();
    }
}

void FileManager::stop() {
    {
        std::lock_guard<std::mutex> lock(Mutex);
        Stopping = true;
    }
    Ready.notify_one();
}

std::vector<uint8_t> FileManager::readPiece(uint32_t Index) {
    std::vector<uint8_t> Buffer(getPieceSize(Index));
    
    std::lock_guard<std::mutex> lock(FileMutex);
    File.seekg(static_cast<std::streamoff>(Index) * PieceSize, std::ios::beg);
    File.read(reinterpret_cast<char*>(Buffer.data()), Buffer.size());
    if (!File) {
        File.clear();
        throw std::runtime_error("Failed to read piece " + std::to_string(Index));
    }
    return Buffer;
}

