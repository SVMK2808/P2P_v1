#include "../include/TrackerCommunicator.h"
#include <iostream>
#include <fstream>
#include <sstream>
#include <unistd.h>
#include <arpa/inet.h>
#include <cstring>

TrackerCommunicator::TrackerCommunicator(const std::string &trackerIP, int trackerPort)
    : trackerIP(trackerIP), trackerPort(trackerPort), sockFd(-1)
{
}

bool TrackerCommunicator::connectToTracker()
{
    sockFd = socket(AF_INET, SOCK_STREAM, 0);
    if (sockFd < 0)
    {
        perror("socket");
        return false;
    }

    struct sockaddr_in trackerAddr{};
    trackerAddr.sin_family = AF_INET;
    trackerAddr.sin_port = htons(trackerPort);

    if (inet_pton(AF_INET, trackerIP.c_str(), &trackerAddr.sin_addr) <= 0)
    {
        perror("inet_pton");
        close(sockFd);
        sockFd = -1;
        return false;
    }

    if (connect(sockFd, (struct sockaddr *)&trackerAddr, sizeof(trackerAddr)) < 0)
    {
        perror("connect");
        close(sockFd);
        sockFd = -1;
        return false;
    }

    std::cout << "[TrackerCommunicator] Connected to tracker at "
              << trackerIP << ":" << trackerPort << "\n";

    return true;
}

bool TrackerCommunicator::sendCommand(const std::string &cmd, std::string &response)
{
    if (sockFd < 0)
    {
        std::cerr << "[TrackerCommunicator] No tracker connection.\n";
        return false;
    }

    if (send(sockFd, cmd.c_str(), cmd.size(), 0) < 0)
    {
        perror("send");
        return false;
    }

    char buffer[4096];
    ssize_t len = recv(sockFd, buffer, sizeof(buffer) - 1, 0);
    if (len < 0)
    {
        perror("recv");
        return false;
    }

    buffer[len] = '\0';
    response.assign(buffer);
    return true;
}

void TrackerCommunicator::disconnect()
{
    if (sockFd >= 0)
    {
        close(sockFd);
        sockFd = -1;
    }
}

std::string TrackerCommunicator::getTrackerIP() const { return trackerIP; }
int TrackerCommunicator::getTrackerPort() const { return trackerPort; }
