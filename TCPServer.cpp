#include "TCPServer.h"

TCPServer::TCPServer(std::uint16_t p) : port(p) {}

void TCPServer::start() {
    int socket = socket(AF_INET, SOCK_STREAM, 0);
    
}
