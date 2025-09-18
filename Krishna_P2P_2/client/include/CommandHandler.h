#pragma once
#include <string>
#include "TrackerCommunicator.h"
#include "PeerServer.h"

class CommandHandler
{
public:
    CommandHandler(TrackerCommunicator &tracker, PeerServer &server);

    bool handleCommand(const std::string &input);

    void setMyIP(const std::string &ip) { myIP = ip; }
    std::string getCurrentUser() const { return currentUser; }

private:
    TrackerCommunicator &tracker;
    PeerServer &server;
    std::string myIP;
    std::string currentUser;
    bool isSuccess(const std::string &resp) const;

    void cmdCreateGroup(const std::string &groupID);
    void cmdUploadFile(const std::string &groupID, const std::string &filePath);
    void cmdListGroups();
    void cmdListFiles(const std::string &groupID);
    void cmdDownloadFile(const std::string &groupID, const std::string &filename);
    void cmdStopShare(const std::string &groupID, const std::string &filename);
    void cmdShowDownloads();
    void cmdCreateUser(const std::string &user, const std::string &pass);
    void cmdLogin(const std::string &user, const std::string &pass);
    void cmdLogout();
    void cmdJoinGroup(const std::string &groupID);
    void cmdListRequests(const std::string &groupID);
    void cmdAcceptRequest(const std::string &groupID, const std::string &userID);

    void splitFileIntoPieces(const std::string &groupID, const std::string &filePath);
};