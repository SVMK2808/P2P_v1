#ifndef TRACKER_SYNC_H
#define TRACKER_SYNC_H

#include "TrackerDatabase.h"
#include <string>

class TrackerSync
{
private:
    std::string myIP;
    int myPort;
    std::string peerTrackerIP;
    int peerTrackerPort;
    TrackerDatabase &db;

public:
    TrackerSync(const std::string &myIP, int myPort, const std::string &peerIP, int peerPort, TrackerDatabase &db);

    void sendDatabase();
    void receiveDatabase();
    void startPeriodicSync(int intervalSec);
};

#endif
