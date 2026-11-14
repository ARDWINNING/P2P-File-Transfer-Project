#pragma once

#include <cstdint>
#include <atomic>
#include <sys/socket.h>
#include <netinet/in.h>

class TCPServer {
private:
    uint16_t port;
    int serverSocket;
    std::atomic<bool> running;

public:
    TCPServer(uint16_t port);
    ~TCPServer();

    void start();
    int acceptConn();
    void run();
    void stop();

    bool isRunning() const;
};
