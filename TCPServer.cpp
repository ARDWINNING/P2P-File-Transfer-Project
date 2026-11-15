#include "TCPServer.h"

TCPServer::TCPServer(std::uint16_t p) : port(p) {}

void TCPServer::start() {
    int serverSocket = socket(AF_INET, SOCK_STREAM, 0);
    if (serverSocket == -1) {
        perror("socket failed");
        return;
    }

    int opt = 1;
    if (setsockopt(serverSocket, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        perror("setsockopt(SO_REUSEADDR) failed");
        close(serverSocket);
        return;
    }
    
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons(port);

    if (bind(serverSocket, reinterpret_cast<struct sockaddr*>(&address), sizeof(address)) == -1) {
        perror("bind failed");
        close(serverSocket);
        return;
    }

    if (listen(serverSocket, SOMAXCONN) == -1) {
        perror("listen failed");
        close(serverSocket);
        return;
    }

    running.store(true);

    while (running.load()) {
        sockaddr_in clientAddr{};
        socklen_t clientLen = sizeof(clientAddr);
        
        int clientFd = accept(serverSocket, reinterpret_cast<struct sockaddr*>(&clientAddr), &clientLen);
        if (clientFd == -1) {
            perror("accept failed");
            continue;
        }

        // transfer the client socket connection to the peer connection

        close(clientFd); // remove this after peer connection code is done
    }

    close(serverSocket);
}
