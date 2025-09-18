#include "../include/TrackerSync.h"
#include <iostream>
#include <thread>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <cstring>

TrackerSync::TrackerSync(const std::string &myIP, int myPort,
                         const std::string &peerIP, int peerPort,
                         TrackerDatabase &db)
    : myIP(myIP), myPort(myPort), peerTrackerIP(peerIP), peerTrackerPort(peerPort), db(db) {}

// Send our database to peer tracker
void TrackerSync::sendDatabase()
{
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0)
    {
        std::cerr << "Error: Could not create socket\n";
        return;
    }

    sockaddr_in peerAddr{};
    peerAddr.sin_family = AF_INET;
    peerAddr.sin_port = htons(peerTrackerPort);
    inet_pton(AF_INET, peerTrackerIP.c_str(), &peerAddr.sin_addr);

    if (connect(sock, (sockaddr *)&peerAddr, sizeof(peerAddr)) < 0)
    {
        std::cerr << "Error: Could not connect to peer tracker\n";
        close(sock);
        return;
    }

    std::string data = db.serializeDatabase();
    send(sock, data.c_str(), data.size(), 0);

    close(sock);
}

// Receive database from peer tracker
void TrackerSync::receiveDatabase()
{
    int serverSock = socket(AF_INET, SOCK_STREAM, 0);
    if (serverSock < 0)
    {
        std::cerr << "Error: Could not create server socket\n";
        return;
    }

    sockaddr_in serverAddr{};
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_port = htons(myPort);
    serverAddr.sin_addr.s_addr = INADDR_ANY;

    if (bind(serverSock, (sockaddr *)&serverAddr, sizeof(serverAddr)) < 0)
    {
        std::cerr << "Error: Could not bind server socket\n";
        close(serverSock);
        return;
    }

    if (listen(serverSock, 5) < 0)
    {
        std::cerr << "Error: Could not listen on server socket\n";
        close(serverSock);
        return;
    }

    while (true)
    {
        int clientSock = accept(serverSock, nullptr, nullptr);
        if (clientSock < 0)
        {
            std::cerr << "Error: Failed to accept connection\n";
            continue;
        }

        char buffer[4096];
        std::string receivedData;
        int bytesRead;
        while ((bytesRead = recv(clientSock, buffer, sizeof(buffer), 0)) > 0)
        {
            receivedData.append(buffer, bytesRead);
        }

        if (!receivedData.empty())
        {
            db.mergeDatabase(receivedData); // ✅ directly use mergeDatabase
        }

        close(clientSock);
    }

    close(serverSock);
}

// Start periodic sync thread
void TrackerSync::startPeriodicSync(int intervalSec)
{
    std::thread([this, intervalSec]()
                {
                    while (true)
                    {
                        sendDatabase();
                        std::this_thread::sleep_for(std::chrono::seconds(intervalSec));
                    } })
        .detach();
}
