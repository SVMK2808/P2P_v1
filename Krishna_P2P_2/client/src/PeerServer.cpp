#include "../include/PeerServer.h"
#include <iostream>
#include <cstring>
#include <unistd.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <fcntl.h>
#include <sstream>

PeerServer::PeerServer(int port) : listenFd(-1), port(port), running(false) {}

void PeerServer::start()
{
    if (running)
    {
        std::cerr << "[PeerServer] Already running, ignoring start()\n";
        return;
    }
    running = true;

    struct sockaddr_in serverAddr{};
    listenFd = socket(AF_INET, SOCK_STREAM, 0);
    if (listenFd < 0)
    {
        perror("socket");
        exit(EXIT_FAILURE);
    }

    int opt = 1;
    setsockopt(listenFd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    serverAddr.sin_family = AF_INET;
    serverAddr.sin_port = htons(port);
    serverAddr.sin_addr.s_addr = INADDR_ANY;

    if (bind(listenFd, (struct sockaddr *)&serverAddr, sizeof(serverAddr)) < 0)
    {
        perror("bind");
        close(listenFd);
        exit(EXIT_FAILURE);
    }

    struct sockaddr_in assignedAddr{};
    socklen_t len = sizeof(assignedAddr);
    if (getsockname(listenFd, (struct sockaddr *)&assignedAddr, &len) == 0)
    {
        port = ntohs(assignedAddr.sin_port);
        printf("Bound to port %d\n", port);
    }
    else
    {
        perror("getsockname");
    }

    if (listen(listenFd, 10) < 0)
    {
        perror("listen");
        close(listenFd);
        exit(EXIT_FAILURE);
    }

    std::cout << "[PeerServer] Bound and Listening on the port :" << port << "\n";
    pthread_create(&serverThread, nullptr, listenLoop, this);
}

void *PeerServer::listenLoop(void *arg)
{
    PeerServer *server = static_cast<PeerServer *>(arg);

    std::cout << "[PeerServer] Listening on port " << server->port << std::endl;

    while (server->running)
    {
        struct sockaddr_in clientAddr{};
        socklen_t addrLen = sizeof(clientAddr);

        int connFd = accept(server->listenFd, (struct sockaddr *)&clientAddr, &addrLen);
        if (connFd < 0)
        {
            perror("accept");
            continue;
        }

        pthread_t handlerThread;
        int *fd = new int(connFd);
        pthread_create(&handlerThread, nullptr, handleRequest, fd);
        pthread_detach(handlerThread);
    }

    return nullptr;
}

void *PeerServer::handleRequest(void *connFdPtr)
{
    int connFd = *(int *)connFdPtr;
    delete (int *)connFdPtr;

    char buffer[1024] = {0};
    ssize_t bytesRead = read(connFd, buffer, sizeof(buffer));
    if (bytesRead <= 0)
    {
        close(connFd);
        return nullptr;
    }

    std::string request(buffer, bytesRead);
    std::cout << "[PeerServer] Received: " << request << std::endl;

    // Requests:
    // 1) GET <group_id> <filename> <piece_no>
    // 2) BITFIELD <group_id> <filename>
    std::istringstream iss(request);
    std::string command;
    iss >> command;
    if (command == "GET")
    {
        std::string groupId, filename;
        int pieceNo;
        iss >> groupId >> filename >> pieceNo;

        // Construct piece path: ./pieces/<groupId>_<filename>_<pieceNo>
        std::string piecePath = "pieces/" + groupId + "_" + filename + "_" + std::to_string(pieceNo);
        int fd = open(piecePath.c_str(), O_RDONLY);
        if (fd < 0)
        {
            perror("[PeerServer] open failed");
            close(connFd);
            return nullptr;
        }

        char pieceBuffer[512 * 1024]; // 512 KB
        ssize_t pieceSize = read(fd, pieceBuffer, sizeof(pieceBuffer));
        close(fd);

        if (pieceSize > 0)
        {
            send(connFd, pieceBuffer, pieceSize, 0);
            std::cout << "[PeerServer] Sent " << pieceSize << " bytes of piece " << pieceNo << std::endl;
        }
        else
        {
            std::cerr << "[PeerServer] Failed to read piece" << std::endl;
        }

        close(connFd);
        return nullptr;
    }
    else if (command == "BITFIELD")
    {
        std::string groupId, filename;
        iss >> groupId >> filename;

        // Build a bitfield by probing sequential piece files until a gap of N not found
        // For simplicity, scan up to a reasonable max (e.g., 8192 pieces)
        const int maxPieces = 8192;
        std::string bitfield;
        bitfield.reserve(maxPieces);
        int lastFound = -1;
        for (int i = 0; i < maxPieces; ++i)
        {
            std::string piecePath = "pieces/" + groupId + "_" + filename + "_" + std::to_string(i);
            int fd = open(piecePath.c_str(), O_RDONLY);
            if (fd >= 0)
            {
                bitfield.push_back('1');
                lastFound = i;
                close(fd);
            }
            else
            {
                bitfield.push_back('0');
            }
            // Optional early stop: if we've passed lastFound by more than 64 indices, break
            if (lastFound >= 0 && i - lastFound > 64)
                break;
        }

        bitfield.push_back('\n');
        send(connFd, bitfield.c_str(), bitfield.size(), 0);
        close(connFd);
        return nullptr;
    }
    else
    {
        std::cerr << "[PeerServer] Invalid request: " << request << std::endl;
        close(connFd);
        return nullptr;
    }
}

int PeerServer::getPort() const
{
    return port;
}

void PeerServer::stop()
{
    running = false;
    if (listenFd >= 0)
        close(listenFd);
    pthread_join(serverThread, nullptr);
}
