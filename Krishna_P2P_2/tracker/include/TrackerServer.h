#ifndef TRACKER_SERVER_H
#define TRACKER_SERVER_H

#include <string>
#include <vector>
#include <unordered_map>
#include <thread>
#include <mutex>
#include <atomic>
#include <netinet/in.h>
#include "PeerInfo.h"
#include "TrackerDatabase.h"
#include "TrackerSync.h"

class TrackerServer
{
private:
    std::string trackerFilePath;
    int trackerId;
    std::string myIP;
    int myPort;

    int serverSock;
    std::atomic<bool> running;

    std::vector<std::pair<std::string, int>> trackerList;

    TrackerDatabase &db;
    TrackerSync &syncManager;

    void loadTrackerInfo();
    void bindAndListen();
    void acceptConnections();
    void initSync(std::vector<std::pair<std::string, int>> &trackerList);
    void handleClient(int clientSock, sockaddr_in clientAddr);

public:
    TrackerServer(const std::string &trackerFile, int id,
                  TrackerDatabase &database, TrackerSync &sync);
    ~TrackerServer();

    void start();
    void stop();
};

#endif