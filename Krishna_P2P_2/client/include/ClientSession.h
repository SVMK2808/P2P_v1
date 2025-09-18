#pragma once
#include "PeerServer.h"
#include "TrackerCommunicator.h"
#include "CommandHandler.h"

class ClientSession
{
public:
    ClientSession(const std::string &trackerAddr, const std::string &trackerConfigPath);
    void start();

    std::string getMyIP() const { return myIP; }
    int getMyPort() const { return myPort; }
    TrackerCommunicator &getTracker();

private:
    std::string trackerIP;
    int trackerPort;
    std::string trackerConfigPath;

    std::string myIP;
    int myPort;

    PeerServer peerServer;
    TrackerCommunicator tracker;
    CommandHandler commandHandler;

    std::string detectLocalIP(const std::string &remoteIP, int remotePort) const;
};