#include "../include/PeerInfo.h"

PeerInfo::PeerInfo(const std::string &ip, int port)
    : ip(ip), port(port) {}

std::string PeerInfo::getIP() const
{
    return ip;
}

int PeerInfo::getPort() const
{
    return port;
}

void PeerInfo::addFile(const std::string &filename)
{
    files.insert(filename);
}

void PeerInfo::removeFile(const std::string &filename)
{
    files.erase(filename);
}

bool PeerInfo::hasFile(const std::string &filename)
{
    return files.find(filename) != files.end();
}

std::set<std::string> PeerInfo::getFiles() const
{
    return files;
}

bool PeerInfo::operator<(const PeerInfo &other) const
{
    if (ip == other.ip)
    {
        return port < other.port;
    }
    return ip < other.ip;
}
