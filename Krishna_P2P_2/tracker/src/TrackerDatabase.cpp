#include "../include/TrackerDatabase.h"
#include "../include/PeerInfo.h"
#include <sstream>
#include <algorithm>
#include <unistd.h>
#include <iostream>
#include <arpa/inet.h>
#include <unordered_set>

void TrackerDatabase::addPeerForFile(const std::string &filename, const PeerInfo &peer)
{
    std::lock_guard<std::mutex> lock(dbMutex);
    auto &peers = fileToPeers[filename];

    // Avoid duplicate entries
    auto it = std::find_if(peers.begin(), peers.end(), [&](const PeerInfo &p)
                           { return p.getIP() == peer.getIP() && p.getPort() == peer.getPort(); });

    if (it == peers.end())
    {
        peers.push_back(peer);
        std::cout << "[TrackerDatabase] Added peer " << peer.getIP() << ":" << peer.getPort()
                  << " for file " << filename << "\n";
    }
}

void TrackerDatabase::removePeer(const std::string &filename, const std::string &ip, int port)
{
    std::lock_guard<std::mutex> lock(dbMutex);
    auto it = fileToPeers.find(filename);
    if (it != fileToPeers.end())
    {
        auto &peers = it->second;
        peers.erase(std::remove_if(peers.begin(), peers.end(), [&](const PeerInfo &p)
                                   { return p.getIP() == ip && p.getPort() == port; }),
                    peers.end());

        std::cout << "[TrackerDatabase] Removed peer " << ip << ":" << port
                  << " from file " << filename << "\n";
    }
}

std::vector<PeerInfo> TrackerDatabase::getPeersForFile(const std::string &filename)
{
    std::lock_guard<std::mutex> lock(dbMutex);
    auto it = fileToPeers.find(filename);
    if (it != fileToPeers.end())
    {
        return it->second; // copy out
    }
    return {};
}

std::string TrackerDatabase::serializeDatabase() const
{
    std::lock_guard<std::mutex> lock(dbMutex);
    std::ostringstream oss;

    for (const auto &entry : fileToPeers)
    {
        const auto &filename = entry.first;
        for (const auto &peer : entry.second)
        {
            oss << filename << " " << peer.getIP() << " " << peer.getPort() << "\n";
        }
    }

    return oss.str();
}

void TrackerDatabase::mergeDatabase(const std::string &serializedData)
{
    std::lock_guard<std::mutex> lock(dbMutex);
    std::istringstream iss(serializedData);
    std::string filename, ip;
    int port;

    while (iss >> filename >> ip >> port)
    {
        PeerInfo peer(ip, port);
        auto &peers = fileToPeers[filename];

        auto it = std::find_if(peers.begin(), peers.end(), [&](const PeerInfo &p)
                               { return p.getIP() == ip && p.getPort() == port; });

        if (it == peers.end())
        {
            peers.push_back(peer);
        }
    }

    std::cout << "[TrackerDatabase] Merged external database.\n";
}

void TrackerDatabase::handlePeerRequest(const std::string &request, int clientSock)
{
    std::istringstream iss(request);
    std::string command;
    iss >> command;


    // ---- User Management ----
    if (command == "create_user")
    {
        std::string userId, passwd;
        iss >> userId >> passwd;
        {
            std::lock_guard<std::mutex> lock(dbMutex);
            if (userId.empty() || passwd.empty())
        {
            std::string resp = "ERROR: Invalid args\n";
            std::cout << "[DB] CREATE_USER invalid args\n";
            send(clientSock, resp.c_str(), resp.size(), 0);
        }
        else if (users.find(userId) != users.end())
        {
            std::string resp = "USER_EXISTS\n";
            std::cout << "[DB] CREATE_USER user exists user=" << userId << "\n";
            send(clientSock, resp.c_str(), resp.size(), 0);
        }
        else
        {
            users[userId] = passwd;
            loggedIn[userId] = false;
            std::string resp = "USER_CREATED\n";
            std::cout << "[DB] CREATE_USER user=" << userId << " password=" << passwd << "\n";
            send(clientSock, resp.c_str(), resp.size(), 0);
        }
        }
    }
    else if (command == "login")
    {
        std::string userId, passwd;
        iss >> userId >> passwd;
        bool ok = false;
        {
            std::lock_guard<std::mutex> lock(dbMutex);
            auto it = users.find(userId);
            if (it != users.end() && it->second == passwd)
            {
                loggedIn[userId] = true;
                ok = true;
            }
        }
        if (ok)
        {
            std::string resp = "LOGIN_SUCCESS\n";
            std::cout << "[DB] LOGIN success user=" << userId << " password=" << passwd << "\n";
            send(clientSock, resp.c_str(), resp.size(), 0);
        }
        else
        {
            std::string resp = "LOGIN_FAILED\n";
            std::cout << "[DB] LOGIN failed user=" << userId << " password=" << passwd << "\n";
            send(clientSock, resp.c_str(), resp.size(), 0);
        }
    }
    else if (command == "logout")
    {
        std::string userId;
        iss >> userId;
        if (!userId.empty())
        {
            std::lock_guard<std::mutex> lock(dbMutex);
            loggedIn[userId] = false;
        }
        std::string resp = "LOGOUT_SUCCESS\n";
        std::cout << "[DB] LOGOUT user=" << userId << "\n";
        send(clientSock, resp.c_str(), resp.size(), 0);
    }

    // ---- Group Management ----
    else if (command == "create_group")
    {
        std::string groupId, ownerId;
        iss >> groupId >> ownerId; // ownerId optional (for backward compatibility)
        if (groupId.empty())
        {
            std::string resp = "ERROR: Invalid args\n";
            std::cout << "[DB] CREATE_GROUP invalid args\n";
            send(clientSock, resp.c_str(), resp.size(), 0);
        }
        else
        {
            bool exists = false;
            {
                std::lock_guard<std::mutex> lock(dbMutex);
                exists = (groupMembers.find(groupId) != groupMembers.end());
                if (!exists)
                {
                    groupMembers[groupId] = {};
                    if (!ownerId.empty())
                    {
                        groupOwner[groupId] = ownerId;
                        groupMembers[groupId].push_back(ownerId);
                    }
                }
            }
            if (exists)
            {
                std::string resp = "GROUP_EXISTS\n";
                std::cout << "[DB] CREATE_GROUP exists group=" << groupId << "\n";
                send(clientSock, resp.c_str(), resp.size(), 0);
            }
            else
            {
                std::string resp = "GROUP_CREATED\n";
                std::cout << "[DB] CREATE_GROUP group=" << groupId;
                if (!ownerId.empty()) std::cout << " owner=" << ownerId;
                std::cout << "\n";
                send(clientSock, resp.c_str(), resp.size(), 0);
            }
        }
    }
    else if (command == "join_group")
    {
        std::string groupId, userId;
        iss >> groupId >> userId; // require userId
        if (groupId.empty() || userId.empty())
        {
            std::string resp = "ERROR: Invalid args\n";
            std::cout << "[DB] JOIN_GROUP invalid args\n";
            send(clientSock, resp.c_str(), resp.size(), 0);
        }
        else
        {
            bool alreadyMember = false;
            {
                std::lock_guard<std::mutex> lock(dbMutex);
                auto &members = groupMembers[groupId];
                if (std::find(members.begin(), members.end(), userId) != members.end())
                {
                    alreadyMember = true;
                }
                else
                {
                    auto &reqs = joinReqs[groupId];
                    if (std::find(reqs.begin(), reqs.end(), userId) == reqs.end())
                        reqs.push_back(userId);
                }
            }
            if (alreadyMember)
            {
                std::string resp = "ALREADY_MEMBER\n";
                std::cout << "[DB] JOIN_GROUP already member group=" << groupId << " user=" << userId << "\n";
                send(clientSock, resp.c_str(), resp.size(), 0);
            }
            else
            {
                std::string resp = "JOIN_REQUEST_SENT\n";
                std::cout << "[DB] JOIN_GROUP request queued group=" << groupId << " user=" << userId << "\n";
                send(clientSock, resp.c_str(), resp.size(), 0);
            }
        }
    }
    else if (command == "leave_group")
    {
        std::string groupId;
        iss >> groupId;
        // TODO: Remove from group
        std::string resp = "LEFT_GROUP\n";
        std::cout << "[DB] LEAVE_GROUP group=" << groupId << "\n";
        send(clientSock, resp.c_str(), resp.size(), 0);
    }
    else if (command == "list_requests")
    {
        std::string groupId, userId;
        iss >> groupId >> userId; // only owner can list
        if (groupId.empty())
        {
            std::string resp = "ERROR: Invalid args\n";
            std::cout << "[DB] LIST_REQUESTS invalid args\n";
            send(clientSock, resp.c_str(), resp.size(), 0);
        }
        else
        {
            bool authorized = true;
            std::ostringstream oss;
            {
                std::lock_guard<std::mutex> lock(dbMutex);
                if (!userId.empty() && groupOwner[groupId] != userId)
                    authorized = false;
                if (authorized)
                {
                    for (auto &u : joinReqs[groupId])
                        oss << u << "\n";
                }
            }
            if (!authorized)
            {
                std::string resp = "UNAUTHORIZED\n";
                std::cout << "[DB] LIST_REQUESTS unauthorized group=" << groupId << " user=" << userId << "\n";
                send(clientSock, resp.c_str(), resp.size(), 0);
            }
            else
            {
                std::string resp = oss.str();
                std::cout << "[DB] LIST_REQUESTS group=" << groupId << " count=" << (resp.empty()?0:std::count(resp.begin(), resp.end(),'\n')) << "\n";
                send(clientSock, resp.c_str(), resp.size(), 0);
            }
        }
    }
    else if (command == "accept_request")
    {
        std::string groupId, userId, ownerId;
        iss >> groupId >> userId >> ownerId; // ownerId required for authorization
        if (groupId.empty() || userId.empty())
        {
            std::string resp = "ERROR: Invalid args\n";
            std::cout << "[DB] ACCEPT_REQUEST invalid args\n";
            send(clientSock, resp.c_str(), resp.size(), 0);
        }
        else
        {
            bool authorized = true;
            bool accepted = false;
            {
                std::lock_guard<std::mutex> lock(dbMutex);
                if (!ownerId.empty() && groupOwner[groupId] != ownerId)
                {
                    authorized = false;
                }
                else
                {
                    auto &reqs = joinReqs[groupId];
                    auto it = std::find(reqs.begin(), reqs.end(), userId);
                    if (it != reqs.end())
                    {
                        reqs.erase(it);
                        groupMembers[groupId].push_back(userId);
                        accepted = true;
                    }
                }
            }
            if (!authorized)
            {
                std::string resp = "UNAUTHORIZED\n";
                std::cout << "[DB] ACCEPT_REQUEST unauthorized group=" << groupId << " owner=" << ownerId << "\n";
                send(clientSock, resp.c_str(), resp.size(), 0);
            }
            else if (accepted)
            {
                std::string resp = "REQUEST_ACCEPTED\n";
                std::cout << "[DB] ACCEPT_REQUEST accepted group=" << groupId << " user=" << userId << " by=" << ownerId << "\n";
                send(clientSock, resp.c_str(), resp.size(), 0);
            }
            else
            {
                std::string resp = "NO_REQUEST\n";
                std::cout << "[DB] ACCEPT_REQUEST no pending request group=" << groupId << " user=" << userId << "\n";
                send(clientSock, resp.c_str(), resp.size(), 0);
            }
        }
    }
    else if (command == "list_groups")
    {
        std::ostringstream oss;
        for (auto &entry : groupMembers)
        {
            oss << entry.first << "\n";
        }
        std::string resp = oss.str();
        std::cout << "[DB] LIST_GROUPS count=" << groupMembers.size() << "\n";
        send(clientSock, resp.c_str(), resp.size(), 0);
    }

    // ---- File Management ----
    else if (command == "list_files")
    {
        std::string groupId;
        iss >> groupId;
        std::ostringstream oss;
        int count = 0;
        {
            std::lock_guard<std::mutex> lock(dbMutex);
            auto it = groupFiles.find(groupId);
            if (it != groupFiles.end())
            {
                for (const auto &fname : it->second)
                {
                    auto pit = fileToPeers.find(fname);
                    if (pit != fileToPeers.end() && !pit->second.empty())
                    {
                        oss << fname << "\n";
                        count++;
                    }
                }
            }
        }
        std::string resp = oss.str();
        std::cout << "[DB] LIST_FILES group=" << groupId << " files=" << count << "\n";
        send(clientSock, resp.c_str(), resp.size(), 0);
    }
    else if (command == "upload_file")
    {
        std::string filePath, groupId;
        iss >> filePath >> groupId;
        std::string ip;
        int port;
        iss >> ip >> port; // assume client sends its own IP/port
        addPeerForFile(filePath, PeerInfo(ip, port));
        {
            std::lock_guard<std::mutex> lock(dbMutex);
            groupFiles[groupId].insert(filePath);
        }
        std::string resp = "FILE_UPLOADED\n";
        std::cout << "[DB] UPLOAD_FILE file=" << filePath << " group=" << groupId << " peer=" << ip << ":" << port << "\n";
        send(clientSock, resp.c_str(), resp.size(), 0);
    }
    else if (command == "download_file")
    {
        std::string groupId, fileName, destPath;
        iss >> groupId >> fileName >> destPath;
        auto peers = getPeersForFile(fileName);
        std::ostringstream oss;
        for (auto &p : peers)
        {
            oss << p.getIP() << ":" << p.getPort() << "\n";
        }
        std::string resp = oss.str();
        std::cout << "[DB] DOWNLOAD_FILE group=" << groupId << " file=" << fileName << " peers=" << peers.size() << "\n";
        send(clientSock, resp.c_str(), resp.size(), 0);
    }
    else if (command == "stop_share")
    {
        std::string groupId, fileName;
        iss >> groupId >> fileName;
        std::string ip;
        int port;
        iss >> ip >> port;
        removePeer(fileName, ip, port);
        std::string resp = "STOPPED_SHARING\n";
        std::cout << "[DB] STOP_SHARE group=" << groupId << " file=" << fileName << " peer=" << ip << ":" << port << "\n";
        send(clientSock, resp.c_str(), resp.size(), 0);
    }
    else if (command == "download_start")
    {
        std::string groupId, fileName, userId;
        iss >> groupId >> fileName >> userId;
        {
            std::lock_guard<std::mutex> lock(dbMutex);
            // Track downloading; we only need sets; reuse groupFiles for discoverability
            downloading[userId].insert(groupId + "\t" + fileName);
            completedDownloads[userId].erase(groupId + "\t" + fileName);
        }
        std::string resp = "OK\n";
        std::cout << "[DB] DOWNLOAD_START user=" << userId << " group=" << groupId << " file=" << fileName << "\n";
        send(clientSock, resp.c_str(), resp.size(), 0);
    }
    else if (command == "download_complete")
    {
        std::string groupId, fileName, userId;
        iss >> groupId >> fileName >> userId;
        {
            std::lock_guard<std::mutex> lock(dbMutex);
            downloading[userId].erase(groupId + "\t" + fileName);
            completedDownloads[userId].insert(groupId + "\t" + fileName);
        }
        std::string resp = "OK\n";
        std::cout << "[DB] DOWNLOAD_COMPLETE user=" << userId << " group=" << groupId << " file=" << fileName << "\n";
        send(clientSock, resp.c_str(), resp.size(), 0);
    }
    else if (command == "show_downloads")
    {
        std::string userId;
        iss >> userId;
        std::ostringstream oss;
        int dcount=0, ccount=0;
        {
            std::lock_guard<std::mutex> lock(dbMutex);
            for (const auto &k : downloading[userId])
            {
                size_t tab = k.find('\t');
                std::string g = k.substr(0, tab);
                std::string f = k.substr(tab+1);
                oss << "[D] " << g << " " << f << "\n";
                dcount++;
            }
            for (const auto &k : completedDownloads[userId])
            {
                size_t tab = k.find('\t');
                std::string g = k.substr(0, tab);
                std::string f = k.substr(tab+1);
                oss << "[C] " << g << " " << f << "\n";
                ccount++;
            }
        }
        std::string resp = oss.str();
        std::cout << "[DB] SHOW_DOWNLOADS user=" << userId << " D=" << dcount << " C=" << ccount << "\n";
        send(clientSock, resp.c_str(), resp.size(), 0);
    }
    else
    {
        std::string err = "ERROR: Unknown command\n";
        std::cout << "[DB] UNKNOWN_CMD raw='" << request << "'\n";
        send(clientSock, err.c_str(), err.size(), 0);
    }
}
