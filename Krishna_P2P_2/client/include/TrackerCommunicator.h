#pragma once
#include <string>

class TrackerCommunicator
{
public:
    TrackerCommunicator(const std::string &trackerIP, int trackerPort);

    bool connectToTracker();
    bool sendCommand(const std::string &cmd, std::string &response);
    void disconnect();

    std::string getTrackerIP() const;
    int getTrackerPort() const;

private:
    std::string trackerIP;
    int trackerPort;
    int sockFd;
};