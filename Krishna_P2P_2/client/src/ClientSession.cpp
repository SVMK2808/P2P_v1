#include "../include/ClientSession.h"
#include <iostream>
#include <fstream>
#include <sstream>
#include <thread>
#include <algorithm>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>

ClientSession ::ClientSession(const std::string &trackerAddr, const std::string &trackerConfigPath)
    : peerServer(0), tracker("", 0), commandHandler(tracker, peerServer)
{
    std::ifstream infoFile("../tracker/" + trackerConfigPath);
    if (!infoFile.is_open())
    {
        throw std::runtime_error("Cannot open " + trackerConfigPath + " to verify the tracker.\n");
    }

    bool trackerFound = false;
    std::string line;
    while (std::getline(infoFile, line))
    {
        // trim
        line.erase(line.begin(), std::find_if(line.begin(), line.end(), [](unsigned char ch)
                                              { return !std::isspace(ch); }));
        line.erase(std::find_if(line.rbegin(), line.rend(), [](unsigned char ch)
                                { return !std::isspace(ch); })
                       .base(),
                   line.end());

        if (line.empty())
            continue;

        // Accept both formats: "IP:PORT" and "IP PORT"
        std::string ip;
        std::string portStr;
        size_t colonPos = line.find(':');
        if (colonPos != std::string::npos)
        {
            ip = line.substr(0, colonPos);
            portStr = line.substr(colonPos + 1);
        }
        else
        {
            std::istringstream iss(line);
            iss >> ip >> portStr;
        }

        // Normalize to ip:port format for comparison
        if (!ip.empty() && !portStr.empty())
        {
            // trim any spaces around parts
            ip.erase(ip.begin(), std::find_if(ip.begin(), ip.end(), [](unsigned char ch)
                                              { return !std::isspace(ch); }));
            ip.erase(std::find_if(ip.rbegin(), ip.rend(), [](unsigned char ch)
                                  { return !std::isspace(ch); })
                        .base(),
                    ip.end());
            portStr.erase(portStr.begin(), std::find_if(portStr.begin(), portStr.end(), [](unsigned char ch)
                                                        { return !std::isspace(ch); }));
            portStr.erase(std::find_if(portStr.rbegin(), portStr.rend(), [](unsigned char ch)
                                       { return !std::isspace(ch); })
                              .base(),
                          portStr.end());

            std::string normalized = ip + ":" + portStr;
            if (normalized == trackerAddr)
            {
                trackerFound = true;
                break;
            }
        }
    }
    infoFile.close();

    if (!trackerFound)
    {
        std::cerr << "[Warning] Tracker " << trackerAddr << " is not listed in tracker_info.txt.\n";
    }

    size_t colon = trackerAddr.find(':');
    if (colon == std::string::npos)
    {
        throw std::runtime_error("Invalid tracker address. Expected <IP> : <PORT>");
    }

    trackerIP = trackerAddr.substr(0, colon);
    trackerPort = std::stoi(trackerAddr.substr(colon + 1));

    myIP = detectLocalIP(trackerIP, trackerPort);
    commandHandler.setMyIP(myIP);

    tracker = TrackerCommunicator(trackerIP, trackerPort);
}

void ClientSession::start()
{
    std::thread t(&PeerServer::start, &peerServer);

    // Wait until the peer server binds to a port
    while (peerServer.getPort() == 0)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    myPort = peerServer.getPort();

    // Startup tracker health check
    {
        std::string resp;
        bool online = false;
        try
        {
            if (tracker.connectToTracker())
            {
                // Use a lightweight command that is always safe
                tracker.sendCommand("list_groups", resp);
                tracker.disconnect();
                online = true;
            }
        }
        catch (...)
        {
            online = false;
        }
        if (online)
        {
            std::cout << "[Startup] Tracker reachable at " << trackerIP << ":" << trackerPort << "\n";
        }
        else
        {
            std::cout << "[Startup] Tracker NOT reachable at " << trackerIP << ":" << trackerPort << "\n";
        }
    }

    std::string command;
    std::cout << ">>" << std::flush;
    while (getline(std::cin, command))
    {
        if (command == "quit")
        {
            break;
        }

        commandHandler.handleCommand(command);
        std::cout << ">>" << std::flush;
    }

    peerServer.stop();
    t.join();
}

std::string ClientSession::detectLocalIP(const std::string &remoteIP, int remotePort) const
{
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0)
    {
        perror("socket for local ip detect");
        return "127.0.0.1";
    }

    struct sockaddr_in remoteAddr{};
    remoteAddr.sin_family = AF_INET;
    remoteAddr.sin_port = htons(remotePort);
    inet_pton(AF_INET, remoteIP.c_str(), &remoteAddr.sin_addr);

    connect(s, (struct sockaddr *)&remoteAddr, sizeof(remoteAddr));

    struct sockaddr_in localAddr{};
    socklen_t len = sizeof(localAddr);
    if (getsockname(s, (struct sockaddr *)&localAddr, &len) == 0)
    {
        char buf[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &localAddr.sin_addr, buf, sizeof(buf));
        close(s);
        return std::string(buf);
    }
    close(s);
    return "127.0.0.1";
}

TrackerCommunicator &ClientSession::getTracker() { return tracker; }