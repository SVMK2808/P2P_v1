#pragma once
#include <string>
#include <vector>
#include <map>
#include <atomic>
#include <mutex>
#include "TrackerCommunicator.h"

struct PeerEndpoint {
    std::string ip;
    int port;
};

class Downloader {
public:
    Downloader(TrackerCommunicator &tracker);
    // Returns true if fully downloaded and assembled
    bool downloadFile(const std::string &groupId,
                      const std::string &fileName,
                      const std::string &destPath);

private:
    TrackerCommunicator &tracker;

    std::vector<PeerEndpoint> getPeersFromTracker(const std::string &groupId,
                                                  const std::string &fileName,
                                                  const std::string &destPath);

    std::string fetchBitfield(const PeerEndpoint &peer,
                              const std::string &groupId,
                              const std::string &fileName);

    bool downloadPieceFromPeer(const PeerEndpoint &peer,
                               const std::string &groupId,
                               const std::string &fileName,
                               int pieceIndex,
                               std::string &outPath,
                               double &bytesPerSec);

    bool assembleFile(const std::string &groupId,
                      const std::string &fileName,
                      const std::string &destPath,
                      int totalPieces);
};
