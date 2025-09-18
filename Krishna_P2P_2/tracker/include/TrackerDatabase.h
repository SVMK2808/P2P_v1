#ifndef TRACKER_DATABASE_H
#define TRACKER_DATABASE_H

#include <unordered_map>
#include <mutex>
#include <string>
#include <vector>
#include <unordered_set>
#include "PeerInfo.h"

class TrackerDatabase
{
private:
    std::unordered_map<std::string, std::vector<PeerInfo>> fileToPeers;
    std::unordered_map<std::string, std::unordered_set<std::string>> groupFiles; // groupId -> set of filenames
    // Per-user download tracking: keys are "<groupId>\t<fileName>"
    std::unordered_map<std::string, std::unordered_set<std::string>> downloading;
    std::unordered_map<std::string, std::unordered_set<std::string>> completedDownloads;
    std::unordered_map<std::string, std::vector<std::string>> groupMembers;
    std::unordered_map<std::string, std::string> users;                 // userId -> password
    std::unordered_map<std::string, bool> loggedIn;                     // userId -> loggedIn
    std::unordered_map<std::string, std::string> groupOwner;            // groupId -> owner userId
    std::unordered_map<std::string, std::vector<std::string>> joinReqs; // groupId -> pending userIds
    mutable std::mutex dbMutex;

public:
    void addPeerForFile(const std::string &filename, const PeerInfo &peer);
    void removePeer(const std::string &filename, const std::string &ip, int port);
    std::vector<PeerInfo> getPeersForFile(const std::string &filename);
    std::string serializeDatabase() const;
    void mergeDatabase(const std::string &serializedData);
    void handlePeerRequest(const std::string &request, int clientSock);
};

#endif