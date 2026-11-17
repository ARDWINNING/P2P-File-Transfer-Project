#include "TCPServer.h"
#include "Connections.h"
#include <cstdio>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

TCPServer::TCPServer(std::uint16_t p, Connections* conn) : port(p), parentConnection(conn) {}

bool TCPServer::start() {
    if (listenThread.joinable()) {
        perror("TCPServer already started");
        return false;
    }

    serverSocket = socket(AF_INET, SOCK_STREAM, 0);
    if (serverSocket == -1) {
        perror("socket failed");
        return false;
    }

    int opt = 1;
    if (setsockopt(serverSocket, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        perror("setsockopt(SO_REUSEADDR) failed");
        close(serverSocket);
        serverSocket = -1;
        return false;
    }
    
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons(port);

    if (bind(serverSocket, reinterpret_cast<struct sockaddr*>(&address), sizeof(address)) == -1) {
        perror("bind failed");
        close(serverSocket);
        serverSocket = -1;
        return false;
    }

    if (listen(serverSocket, SOMAXCONN) == -1) {
        perror("listen failed");
        close(serverSocket);
        serverSocket = -1;
        return false;
    }

    running.store(true);
    listenThread = std::thread(&TCPServer::TCPServerListen, this);
    return true;
}

void TCPServer::TCPServerListen() {
    while (running.load()) {
        sockaddr_in clientAddr{};
        socklen_t clientLen = sizeof(clientAddr);
        
        int clientFd = accept(serverSocket, reinterpret_cast<struct sockaddr*>(&clientAddr), &clientLen);
        if (clientFd == -1) {
            if (!running.load()) {
                return;
            }

            perror("accept failed");
            continue;
        }

        // Pass the accepted thread to connections and continue listening
        parentConnection->createAcceptedPeerConnection(clientFd);
    }
}

void TCPServer::stop() {
    if (!running.exchange(false)) {
        return;
    }

    if (serverSocket >= 0) {
        ::shutdown(serverSocket, SHUT_RDWR);
    }

    if (listenThread.joinable()) {
        listenThread.join();
    }

    if (serverSocket >= 0) {
        ::close(serverSocket);
    }

    serverSocket = -1;
}

TCPServer::~TCPServer() {
    stop();
}
