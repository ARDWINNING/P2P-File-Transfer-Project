#pragma once

#include <cstdint>
#include <atomic>
#include <mutex>
#include <thread>

class Connections;

class TCPServer {
private:
    void TCPServerListen();

    uint16_t port;
    int serverSocket = -1;
    std::atomic<bool> running{false};
    Connections* parentConnection;
    std::thread listenThread;


public:
    TCPServer(uint16_t port, Connections* conn);
    ~TCPServer();

    bool start();
    void stop();
};
