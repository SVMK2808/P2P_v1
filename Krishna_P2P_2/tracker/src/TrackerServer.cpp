#include "../include/TrackerServer.h"
#include <iostream>
#include <fstream>
#include <algorithm>
#include <unistd.h>
#include <arpa/inet.h>

TrackerServer::TrackerServer(const std::string &trackerFile, int id,
                             TrackerDatabase &database, TrackerSync &sync)
    : trackerFilePath(trackerFile),
      trackerId(id),
      serverSock(-1),
      running(false),
      db(database),
      syncManager(sync)
{
    loadTrackerInfo();

    if (trackerId < 1 || trackerId > (int)trackerList.size())
    {

        throw std::runtime_error("Invalid tracker ID");
    }

    myIP = trackerList[trackerId - 1].first;
    myPort = trackerList[trackerId - 1].second;

    std::cout << myIP << " " << myPort << "\n";

    initSync(trackerList);
}

TrackerServer::~TrackerServer()
{
    stop();
}

void TrackerServer::initSync(std::vector<std::pair<std::string, int>> &trackerList)
{
    // If only one tracker is configured, do not attempt syncing.
    if (trackerList.size() <= 1)
    {
        std::cout << "[Tracker] Single-tracker mode detected. Syncing disabled.\n";
        return;
    }

    bool foundPeer = false;
    for (size_t i = 0; i < trackerList.size(); i++)
    {
        if ((int)i == trackerId - 1)
            continue; // skip self

        int sock = socket(AF_INET, SOCK_STREAM, 0);
        if (sock < 0)
            continue;

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(trackerList[i].second);
        inet_pton(AF_INET, trackerList[i].first.c_str(), &addr.sin_addr);

        if (connect(sock, (struct sockaddr *)&addr, sizeof(addr)) == 0)
        {
            foundPeer = true;
            close(sock);
            break; // at least one peer is alive
        }
        close(sock);
    }

    if (foundPeer)
    {
        std::cout << "[Tracker] Another tracker is online. Syncing enabled.\n";
        syncManager.startPeriodicSync(5);
    }
    else
    {
        std::cout << "[Tracker] Peer trackers configured but none online. Syncing disabled for now.\n";
    }
}

void TrackerServer::loadTrackerInfo()
{
    std::ifstream file(trackerFilePath);
    if (!file.is_open())
    {
        throw std::runtime_error("Cannot open tracker info file.");
    }

    std::string line;
    while (std::getline(file, line))
    {
        while (!line.empty() && (line.back() == '\n' || line.back() == '\r'))
        {
            line.pop_back();
        }
        char ipBuffer[256];
        int port;
        if (sscanf(line.c_str(), "%255s %d", ipBuffer, &port) == 2)
        {
            std::cout << ipBuffer << " " << port << "\n";
            trackerList.emplace_back(std::string(ipBuffer), port);
        }
    }
}

void TrackerServer::bindAndListen()
{
    serverSock = socket(AF_INET, SOCK_STREAM, 0);
    if (serverSock < 0)
    {
        perror("socket");
        exit(1);
    }
    int opt = 1;
    setsockopt(serverSock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(myPort);
    inet_pton(AF_INET, myIP.c_str(), &addr.sin_addr);

    if (bind(serverSock, (struct sockaddr *)&addr, sizeof(addr)) < 0)
    {
        perror("bind");
        exit(1);
    }

    if (listen(serverSock, 10) < 0)
    {
        perror("listen");
        exit(1);
    }

    std::cout << "[Tracker] Listening on " << myIP << ":" << myPort << "\n";
}

void TrackerServer::acceptConnections()
{
    while (running)
    {
        sockaddr_in clientAddr{};
        socklen_t len = sizeof(clientAddr);
        int clientSock = accept(serverSock, (struct sockaddr *)&clientAddr, &len);
        if (clientSock < 0)
        {
            if (running)
                perror("accept");
            continue;
        }

        std::thread(&TrackerServer::handleClient, this, clientSock, clientAddr).detach();
    }
}

void TrackerServer::handleClient(int clientSock, sockaddr_in clientAddr)
{
    try
    {
        char buffer[1024];
        ssize_t n = recv(clientSock, buffer, sizeof(buffer) - 1, 0);
        if (n <= 0)
        {
            close(clientSock);
            return;
        }

        buffer[n] = '\0';
        std::string request(buffer);

        // Log the requester and the request line (truncate newlines for clarity)
        char ipbuf[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &clientAddr.sin_addr, ipbuf, sizeof(ipbuf));
        int cport = ntohs(clientAddr.sin_port);
        std::string oneline = request;
        oneline.erase(std::remove(oneline.begin(), oneline.end(), '\n'), oneline.end());
        oneline.erase(std::remove(oneline.begin(), oneline.end(), '\r'), oneline.end());
        std::cout << "[Tracker] <= " << ipbuf << ":" << cport << " | " << oneline << "\n";

        // Dispatch to database
        db.handlePeerRequest(request, clientSock);

        std::cout << "[Tracker] => response sent" << "\n";
    }
    catch (const std::exception &ex)
    {
        std::cerr << "[TrackerServer] Error handling client: " << ex.what() << "\n";
    }
    catch (...)
    {
        std::cerr << "[TrackerServer] Unknown error handling client\n";
    }
    close(clientSock);
}

void TrackerServer::start()
{
    running = true;
    bindAndListen();
    acceptConnections();
}

void TrackerServer::stop()
{
    running = false;
    if (serverSock != -1)
        close(serverSock);
}
