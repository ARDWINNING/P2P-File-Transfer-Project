// Create the listening server 
// Accept all incoming connections and hand the socket to connections to create a peerconnection for that socket.

#pragma once

#include <cstdint>
#include <atomic>
#include <sys/socket.h>
#include <netinet/in.h>
#include <cstdio>
#include <unistd.h>

class TCPServer {
private:
    uint16_t port;
    int serverSocket = -1;
    std::atomic<bool> running{false};

public:
    TCPServer(uint16_t port);
    ~TCPServer();

    void start();
    int acceptConn();
    void run();
    void stop();

    bool isRunning() const;
};
