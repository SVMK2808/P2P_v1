#include "include/TrackerServer.h"
#include "include/TrackerDatabase.h"
#include "include/TrackerSync.h"
#include <iostream>
#include <fstream>
#include <thread>
#include <atomic>
#include <string>

std::pair<std::string, int> readTrackerInfo(const std::string &trackerFile, int trackerId)
{
    std::ifstream infile(trackerFile);
    if (!infile)
    {
        throw std::runtime_error("Could not open tracker info file: " + trackerFile);
    }

    std::string ip;
    int port;
    int id = 1;
    while (infile >> ip >> port)
    {
        if (id == trackerId)
        {
            return {ip, port};
        }
        id++;
    }

    throw std::runtime_error("Invalid trackerId: " + std::to_string(trackerId));
}

int main(int argc, char *argv[])
{
    if (argc != 3)
    {
        std::cerr << "Usage: ./tracker <tracker_info.txt> 1/2.\n";
        return 1;
    }

    std::string trackerFile = argv[1];
    int trackerId = std::stoi(argv[2]);

    try
    {
        auto [myIP, myPort] = readTrackerInfo(trackerFile, trackerId);

        int peerId = (trackerId == 1 ? 2 : 1);

        auto [peerIP, peerPort] = readTrackerInfo(trackerFile, peerId);

        TrackerDatabase db;

        TrackerSync sync(myIP, myPort + 1000, peerIP, peerPort + 1000, db);

        TrackerServer server(trackerFile, trackerId, db, sync);

        std::thread listenerThread([&sync]() { sync.receiveDatabase(); });
        listenerThread.detach();

        // Run the tracker server in its own thread so we can handle console commands
        std::thread serverThread([&server]() { server.start(); });

        // Simple console loop: type 'quit' to stop server
        std::string line;
        while (std::getline(std::cin, line))
        {
            // trim trailing CR/LF/spaces
            while (!line.empty() && (line.back() == '\n' || line.back() == '\r' || isspace((unsigned char)line.back())))
                line.pop_back();
            if (line == "quit")
            {
                std::cout << "[Tracker] Shutting down...\n";
                break;
            }
        }

        server.stop();
        if (serverThread.joinable())
            serverThread.join();
    }
    catch (const std::exception &ex)
    {
        std::cerr << "Fatal error: " << ex.what() << "\n";
        return 1;
    }

    return 0;
}
