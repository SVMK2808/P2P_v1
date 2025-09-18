#include "../include/CommandHandler.h"
#include "../include/Downloader.h"
#include <iostream>
#include <sstream>
#include <fstream>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <CommonCrypto/CommonDigest.h>

CommandHandler::CommandHandler(TrackerCommunicator &tracker, PeerServer &server)
    : tracker(tracker), server(server) {}

// Consider common success/failure tokens from tracker responses
bool CommandHandler::isSuccess(const std::string &resp) const
{
    if (resp.empty()) return false;
    // Fail-fast on known failure tokens
    const char *failTokens[] = {"ERROR", "LOGIN_FAILED", "UNAUTHORIZED", "NO_REQUEST"};
    for (auto &t : failTokens)
    {
        if (resp.find(t) != std::string::npos)
            return false;
    }
    return true;
}

bool CommandHandler::handleCommand(const std::string &input)
{
    std::istringstream iss(input);
    std::string cmd;
    iss >> cmd;

    if (cmd == "create_group")
    {
        std::string groupID;
        iss >> groupID;
        cmdCreateGroup(groupID);
        return true;
    }
    else if (cmd == "upload_file")
    {
        // Expected format: upload_file <file_path> <group_id>
        std::string filePath, groupID;
        iss >> filePath >> groupID;
        cmdUploadFile(groupID, filePath);
    }
    else if (cmd == "list_groups")
    {
        cmdListGroups();
    }
    else if (cmd == "list_files")
    {
        std::string groupID;
        iss >> groupID;
        cmdListFiles(groupID);
    }
    else if (cmd == "show_downloads")
    {
        cmdShowDownloads();
        return true;
    }
    else if (cmd == "download_file")
    {
        std::string groupID, fileName;
        iss >> groupID >> fileName;
        cmdDownloadFile(groupID, fileName);
        return true;
    }
    else if (cmd == "stop_share")
    {
        std::string groupID, fileName;
        iss >> groupID >> fileName;
        cmdStopShare(groupID, fileName);
        return true;
    }
    else if (cmd == "create_user")
    {
        std::string user, pass;
        iss >> user >> pass;
        cmdCreateUser(user, pass);
    }
    else if (cmd == "login")
    {
        std::string user, pass;
        iss >> user >> pass;
        cmdLogin(user, pass);
    }
    else if (cmd == "logout")
    {
        cmdLogout();
    }
    else if (cmd == "join_group")
    {
        std::string groupID;
        iss >> groupID;
        cmdJoinGroup(groupID);
    }
    else if (cmd == "list_requests")
    {
        std::string groupID;
        iss >> groupID;
        cmdListRequests(groupID);
    }
    else if (cmd == "accept_request")
    {
        std::string groupID, userID;
        iss >> groupID >> userID;
        cmdAcceptRequest(groupID, userID);
    }
    else if (cmd == "quit")
    {
        return false;
    }
    else
    {
        std::cout << "[CommandHandler] Unkown command. \n";
    }

    return true;
}

void CommandHandler::cmdCreateGroup(const std::string &groupId)
{
    std::string resp;
    if (tracker.connectToTracker())
    {
        // include owner id if logged in
        std::string cmd = "create_group " + groupId;
        if (!currentUser.empty())
            cmd += " " + currentUser;
        tracker.sendCommand(cmd, resp);
        std::cout << resp << std::endl;
        std::cout << (isSuccess(resp) ? "[OK]\n" : "[ERROR]\n");
        tracker.disconnect();
    }
}

static std::string to_hex(const unsigned char *digest, size_t len)
{
    static const char *hex = "0123456789abcdef";
    std::string out;
    out.resize(len * 2);
    for (size_t i = 0; i < len; ++i)
    {
        out[2 * i] = hex[(digest[i] >> 4) & 0xF];
        out[2 * i + 1] = hex[digest[i] & 0xF];
    }
    return out;
}

void CommandHandler::cmdUploadFile(const std::string &groupId, const std::string &filePath)
{
    // Ensure pieces directory exists
    mkdir("pieces", 0755);
    mkdir("meta", 0755);

    // Step 1: split into pieces locally
    // Also compute per-piece SHA1 and whole-file SHA1
    const size_t pieceSize = 512 * 1024; // 512 KB
    int fd = open(filePath.c_str(), O_RDONLY);
    if (fd < 0)
    {
        perror("open");
        return;
    }
    std::string baseName = filePath.substr(filePath.find_last_of("/\\") + 1);
    std::vector<std::string> pieceHashes;
    CC_SHA1_CTX wholeCtx;
    CC_SHA1_Init(&wholeCtx);
    char buffer[pieceSize];
    int pieceNo = 0;
    ssize_t bytesRead;
    long long totalSize = 0;
    while ((bytesRead = read(fd, buffer, pieceSize)) > 0)
    {
        // write piece file
        std::string pieceName = "pieces/" + groupId + "_" + baseName + "_" + std::to_string(pieceNo);
        int outFd = open(pieceName.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (outFd < 0)
        {
            perror("open piece");
            close(fd);
            return;
        }
        write(outFd, buffer, bytesRead);
        close(outFd);

        // piece SHA1
        unsigned char d[CC_SHA1_DIGEST_LENGTH];
        CC_SHA1(reinterpret_cast<const unsigned char *>(buffer), (CC_LONG)bytesRead, d);
        pieceHashes.push_back(to_hex(d, CC_SHA1_DIGEST_LENGTH));

        // whole-file SHA1 update
        CC_SHA1_Update(&wholeCtx, buffer, (CC_LONG)bytesRead);

        totalSize += bytesRead;
        pieceNo++;
    }
    close(fd);
    unsigned char wholeD[CC_SHA1_DIGEST_LENGTH];
    CC_SHA1_Final(wholeD, &wholeCtx);
    std::string wholeHex = to_hex(wholeD, CC_SHA1_DIGEST_LENGTH);

    // Write metadata file
    {
        std::string metaPath = "meta/" + groupId + "_" + baseName + ".meta";
        int mfd = open(metaPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (mfd >= 0)
        {
            std::ostringstream oss;
            oss << "file=" << baseName << "\n";
            oss << "group=" << groupId << "\n";
            oss << "piece_size=524288\n";
            oss << "total_size=" << totalSize << "\n";
            oss << "total_pieces=" << pieceNo << "\n";
            oss << "file_sha1=" << wholeHex << "\n";
            oss << "piece_sha1_list=";
            for (size_t i = 0; i < pieceHashes.size(); ++i)
            {
                if (i) oss << ",";
                oss << pieceHashes[i];
            }
            oss << "\n";
            std::string s = oss.str();
            write(mfd, s.c_str(), s.size());
            close(mfd);
        }
    }

    // Step 2: notify tracker
    std::string resp;
    if (tracker.connectToTracker())
    {
        // Tracker expects: upload_file <filePath> <groupId> <ip> <port>
        std::ostringstream oss;
        // Register using base filename to match download queries; also include piece count (for info)
        oss << "upload_file " << baseName << " " << groupId << " "
            << myIP << " " << server.getPort();
        tracker.sendCommand(oss.str(), resp);
        std::cout << resp << std::endl;
        std::cout << (isSuccess(resp) ? "[OK]\n" : "[ERROR]\n");
        tracker.disconnect();
    }
}

void CommandHandler::cmdListGroups()
{
    std::string resp;
    if (tracker.connectToTracker())
    {
        tracker.sendCommand("list_groups", resp);
        std::cout << resp << std::endl;
        std::cout << (isSuccess(resp) ? "[OK]\n" : "[ERROR]\n");
        tracker.disconnect();
    }
}

void CommandHandler::cmdListFiles(const std::string &groupId)
{
    std::string resp;
    if (tracker.connectToTracker())
    {
        tracker.sendCommand("list_files " + groupId, resp);
        std::cout << resp << std::endl;
        std::cout << (isSuccess(resp) ? "[OK]\n" : "[ERROR]\n");
        tracker.disconnect();
    }
}

void CommandHandler::cmdShowDownloads()
{
    std::string resp;
    if (tracker.connectToTracker())
    {
        std::string user = currentUser.empty() ? "" : currentUser;
        tracker.sendCommand("show_downloads " + user, resp);
        std::cout << resp << std::endl;
        std::cout << (isSuccess(resp) ? "[OK]\n" : "[ERROR]\n");
        tracker.disconnect();
    }
}

void CommandHandler::cmdDownloadFile(const std::string &groupId, const std::string &fileName)
{
    // Notify tracker: download start (for show_downloads)
    if (tracker.connectToTracker())
    {
        std::string user = currentUser.empty() ? "" : currentUser;
        std::string tmp;
        tracker.sendCommand("download_start " + groupId + " " + fileName + " " + user, tmp);
        tracker.disconnect();
    }
    Downloader dl(tracker);
    bool ok = dl.downloadFile(groupId, fileName, ".");
    if (!ok)
    {
        std::cout << "[Downloader] Failed to download file.\n";
        std::cout << "[ERROR]\n";
    }
    else
    {
        std::cout << "[OK]\n";
    }
    // Notify tracker: download completion (or attempt finished)
    if (tracker.connectToTracker())
    {
        std::string user = currentUser.empty() ? "" : currentUser;
        std::string tmp;
        tracker.sendCommand("download_complete " + groupId + " " + fileName + " " + user, tmp);
        tracker.disconnect();
    }
}

void CommandHandler::cmdStopShare(const std::string &groupId, const std::string &fileName)
{
    if (groupId.empty() || fileName.empty())
    {
        std::cout << "ERROR: usage: stop_share <group_id> <file_name>\n";
        return;
    }
    std::string resp;
    if (tracker.connectToTracker())
    {
        std::ostringstream oss;
        // stop_share <groupId> <fileName> <ip> <port>
        oss << "stop_share " << groupId << " " << fileName << " " << myIP << " " << server.getPort();
        tracker.sendCommand(oss.str(), resp);
        std::cout << resp << std::endl;
        std::cout << (isSuccess(resp) ? "[OK]\n" : "[ERROR]\n");
        tracker.disconnect();
    }
}

void CommandHandler::cmdCreateUser(const std::string &user, const std::string &pass)
{
    if (user.empty() || pass.empty())
    {
        std::cout << "ERROR: usage: create_user <user> <pass>\n";
        return;
    }
    std::string resp;
    if (tracker.connectToTracker())
    {
        tracker.sendCommand("create_user " + user + " " + pass, resp);
        std::cout << resp << std::endl;
        std::cout << (isSuccess(resp) ? "[OK]\n" : "[ERROR]\n");
        tracker.disconnect();
    }
}

void CommandHandler::cmdLogin(const std::string &user, const std::string &pass)
{
    if (user.empty() || pass.empty())
    {
        std::cout << "ERROR: usage: login <user> <pass>\n";
        return;
    }
    std::string resp;
    if (tracker.connectToTracker())
    {
        tracker.sendCommand("login " + user + " " + pass, resp);
        std::cout << resp << std::endl;
        std::cout << (isSuccess(resp) ? "[OK]\n" : "[ERROR]\n");
        tracker.disconnect();
        if (resp.find("LOGIN_SUCCESS") != std::string::npos)
            currentUser = user;
    }
}

void CommandHandler::cmdLogout()
{
    std::string resp;
    if (tracker.connectToTracker())
    {
        std::string user = currentUser.empty() ? "" : currentUser;
        tracker.sendCommand("logout " + user, resp);
        std::cout << resp << std::endl;
        std::cout << (isSuccess(resp) ? "[OK]\n" : "[ERROR]\n");
        tracker.disconnect();
        currentUser.clear();
    }
}

void CommandHandler::cmdJoinGroup(const std::string &groupId)
{
    if (groupId.empty())
    {
        std::cout << "ERROR: usage: join_group <group_id>\n";
        return;
    }
    std::string resp;
    if (tracker.connectToTracker())
    {
        // tracker expects: join_group <groupId> <userId>
        std::string user = currentUser.empty() ? "" : currentUser;
        tracker.sendCommand("join_group " + groupId + " " + user, resp);
        std::cout << resp << std::endl;
        std::cout << (isSuccess(resp) ? "[OK]\n" : "[ERROR]\n");
        tracker.disconnect();
    }
}

void CommandHandler::cmdListRequests(const std::string &groupId)
{
    if (groupId.empty())
    {
        std::cout << "ERROR: usage: list_requests <group_id>\n";
        return;
    }
    std::string resp;
    if (tracker.connectToTracker())
    {
        // tracker expects: list_requests <groupId> <ownerId>
        std::string owner = currentUser.empty() ? "" : currentUser;
        tracker.sendCommand("list_requests " + groupId + " " + owner, resp);
        std::cout << resp << std::endl;
        std::cout << (isSuccess(resp) ? "[OK]\n" : "[ERROR]\n");
        tracker.disconnect();
    }
}

void CommandHandler::cmdAcceptRequest(const std::string &groupId, const std::string &userID)
{
    if (groupId.empty() || userID.empty())
    {
        std::cout << "ERROR: usage: accept_request <group_id> <user_id>\n";
        return;
    }
    std::string resp;
    if (tracker.connectToTracker())
    {
        // tracker expects: accept_request <groupId> <userId> <ownerId>
        std::string owner = currentUser.empty() ? "" : currentUser;
        tracker.sendCommand("accept_request " + groupId + " " + userID + " " + owner, resp);
        std::cout << resp << std::endl;
        std::cout << (isSuccess(resp) ? "[OK]\n" : "[ERROR]\n");
        tracker.disconnect();
    }
}

void CommandHandler::splitFileIntoPieces(const std::string &groupId, const std::string &filePath)
{
    // Deprecated: logic moved into cmdUploadFile to include hashing and meta
    // Keep for compatibility if called elsewhere
    const size_t pieceSize = 512 * 1024; // 512 KB
    int fd = open(filePath.c_str(), O_RDONLY);
    if (fd < 0)
    {
        perror("open");
        return;
    }
    char buffer[pieceSize];
    int pieceNo = 0;
    ssize_t bytesRead;
    while ((bytesRead = read(fd, buffer, pieceSize)) > 0)
    {
        std::string pieceName = "pieces/" + groupId + "_" +
                                filePath.substr(filePath.find_last_of("/\\") + 1) + "_" +
                                std::to_string(pieceNo);
        int outFd = open(pieceName.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (outFd < 0)
        {
            perror("open piece");
            break;
        }
        write(outFd, buffer, bytesRead);
        close(outFd);
        pieceNo++;
    }
    close(fd);
    std::cout << "[CommandHandler] File split into " << pieceNo << " pieces.\n";
}
