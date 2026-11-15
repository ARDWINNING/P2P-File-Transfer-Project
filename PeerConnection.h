#pragma once

class PeerConnection {
private:
    int acceptedSocket;

public:
    PeerConnection(int clientFd);
};