#ifndef PEERINFO_H
#define PEERINFO_H

#include <string>
#include <set>

class PeerInfo
{
private:
    std::string ip;
    int port;
    std::set<std::string> files;

public:
    PeerInfo() = default;
    PeerInfo(const std::string &ip, int port);

    std::string getIP() const;
    int getPort() const;

    void addFile(const std::string &filename);
    void removeFile(const std::string &filename);
    bool hasFile(const std::string &filename);
    std::set<std::string> getFiles() const;

    bool operator<(const PeerInfo &other) const;
};

#endif