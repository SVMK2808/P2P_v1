#include "../include/Downloader.h"
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#include <fcntl.h>
#include <algorithm>
#include <sstream>
#include <iostream>
#include <thread>
#include <queue>
#include <chrono>
#include <fstream>
#include <CommonCrypto/CommonDigest.h>

static bool connect_tcp(const std::string &ip, int port, int &out_fd) {
    out_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (out_fd < 0) return false;
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    if (inet_pton(AF_INET, ip.c_str(), &addr.sin_addr) <= 0) {
        close(out_fd); out_fd = -1; return false;
    }
    if (connect(out_fd, (sockaddr*)&addr, sizeof(addr)) < 0) {
        close(out_fd); out_fd = -1; return false;
    }
    return true;
}

Downloader::Downloader(TrackerCommunicator &t) : tracker(t) {}

static bool read_meta(const std::string &groupId,
                      const std::string &fileName,
                      size_t &pieceSize,
                      int &totalPieces,
                      std::vector<std::string> &pieceHashes)
{
    std::string metaPath = "meta/" + groupId + "_" + fileName + ".meta";
    std::ifstream in(metaPath);
    if (!in.is_open()) return false;
    std::string line;
    pieceSize = 512*1024; // default
    totalPieces = 0;
    pieceHashes.clear();
    while (std::getline(in, line))
    {
        if (line.rfind("piece_size=", 0) == 0)
        {
            pieceSize = static_cast<size_t>(std::stoll(line.substr(11)));
        }
        else if (line.rfind("total_pieces=", 0) == 0)
        {
            totalPieces = std::stoi(line.substr(13));
        }
        else if (line.rfind("piece_sha1_list=", 0) == 0)
        {
            std::string csv = line.substr(16);
            std::istringstream iss(csv);
            std::string tok;
            while (std::getline(iss, tok, ','))
            {
                if (!tok.empty()) pieceHashes.push_back(tok);
            }
        }
    }
    if (totalPieces <= 0) totalPieces = static_cast<int>(pieceHashes.size());
    return totalPieces > 0;
}

std::vector<PeerEndpoint> Downloader::getPeersFromTracker(const std::string &groupId,
                                                         const std::string &fileName,
                                                         const std::string &destPath) {
    std::vector<PeerEndpoint> peers;
    std::string resp;
    if (tracker.connectToTracker()) {
        std::cout << "[Downloader] Connected to tracker to fetch peers...\n";
        std::ostringstream oss;
        oss << "download_file " << groupId << " " << fileName << " " << destPath;
        if (tracker.sendCommand(oss.str(), resp)) {
            std::cout << "[Downloader] Tracker peer list:\n" << resp;
            std::istringstream iss(resp);
            std::string line;
            while (std::getline(iss, line)) {
                if (line.empty()) continue;
                auto pos = line.find(':');
                if (pos == std::string::npos) continue;
                PeerEndpoint p{ line.substr(0,pos), 0 };
                p.port = std::stoi(line.substr(pos+1));
                peers.push_back(p);
            }
            std::cout << "[Downloader] Parsed peers: " << peers.size() << "\n";
        }
        tracker.disconnect();
    }
    return peers;
}

std::string Downloader::fetchBitfield(const PeerEndpoint &peer,
                                      const std::string &groupId,
                                      const std::string &fileName) {
    int fd;
    if (!connect_tcp(peer.ip, peer.port, fd)) return "";
    std::cout << "[Downloader] Requesting BITFIELD from " << peer.ip << ":" << peer.port << "...\n";
    std::ostringstream req;
    req << "BITFIELD " << groupId << " " << fileName;
    std::string r = req.str();
    send(fd, r.c_str(), r.size(), 0);
    char buf[65536];
    ssize_t n = recv(fd, buf, sizeof(buf)-1, 0);
    if (n <= 0) { close(fd); return ""; }
    buf[n] = '\0';
    std::string bitfield(buf);
    // trim newline
    if (!bitfield.empty() && bitfield.back()=='\n') bitfield.pop_back();
    close(fd);
    std::cout << "[Downloader] Received BITFIELD of length " << bitfield.size() << " from " << peer.ip << ":" << peer.port << "\n";
    return bitfield;
}

bool Downloader::downloadPieceFromPeer(const PeerEndpoint &peer,
                                       const std::string &groupId,
                                       const std::string &fileName,
                                       int pieceIndex,
                                       std::string &outPath,
                                       double &bytesPerSec) {
    int fd;
    if (!connect_tcp(peer.ip, peer.port, fd)) { std::cout << "[Downloader] connect to peer failed\n"; return false; }
    std::ostringstream req;
    req << "GET " << groupId << " " << fileName << " " << pieceIndex;
    std::string r = req.str();
    auto t0 = std::chrono::steady_clock::now();
    if (send(fd, r.c_str(), r.size(), 0) < 0) { std::cout << "[Downloader] send GET failed\n"; close(fd); return false; }

    // Read up to 512 KB
    const size_t maxPiece = 512 * 1024;
    std::string tmpPath = "/tmp/" + groupId + "_" + fileName + "_" + std::to_string(pieceIndex) + ".part";
    int out = ::open(tmpPath.c_str(), O_CREAT|O_WRONLY|O_TRUNC, 0644);
    if (out < 0) { close(fd); return false; }

    size_t total=0; char buf[8192];
    CC_SHA1_CTX pieceCtx; CC_SHA1_Init(&pieceCtx);
    while (total < maxPiece) {
        ssize_t n = recv(fd, buf, sizeof(buf), 0);
        if (n < 0) { ::close(out); close(fd); return false; }
        if (n == 0) break;
        write(out, buf, n);
        CC_SHA1_Update(&pieceCtx, buf, (CC_LONG)n);
        total += n;
    }
    ::close(out);
    close(fd);
    auto t1 = std::chrono::steady_clock::now();
    double secs = std::chrono::duration<double>(t1 - t0).count();
    bytesPerSec = secs>0 ? (double)total / secs : (double)total;
    outPath = tmpPath;
    if (total>0) std::cout << "[Downloader] Downloaded piece " << pieceIndex << " from " << peer.ip << ":" << peer.port << ", bytes=" << total << " speed(B/s)=" << bytesPerSec << "\n";
    return total>0;
}

bool Downloader::assembleFile(const std::string &groupId,
                              const std::string &fileName,
                              const std::string &destPath,
                              int totalPieces) {
    std::string finalPath = destPath + "/" + fileName;
    int out = ::open(finalPath.c_str(), O_CREAT|O_WRONLY|O_TRUNC, 0644);
    if (out < 0) return false;
    for (int i=0;i<totalPieces;i++) {
        std::string part = "/tmp/" + groupId + "_" + fileName + "_" + std::to_string(i) + ".part";
        int in = ::open(part.c_str(), O_RDONLY);
        if (in < 0) { ::close(out); return false; }
        char buf[8192]; ssize_t n;
        while ((n = read(in, buf, sizeof(buf))) > 0) write(out, buf, n);
        ::close(in);
    }
    ::close(out);
    return true;
}

bool Downloader::downloadFile(const std::string &groupId,
                              const std::string &fileName,
                              const std::string &destPath) {
    // 0) Read metadata
    size_t pieceSize = 512*1024;
    int metaPieces = 0;
    std::vector<std::string> metaHashes;
    bool haveMeta = read_meta(groupId, fileName, pieceSize, metaPieces, metaHashes);
    if (!haveMeta)
    {
        std::cerr << "[Downloader] Metadata not found for " << fileName << ". Proceeding without verification.\n";
    }

    // 1) Peer discovery
    auto peers = getPeersFromTracker(groupId, fileName, destPath);
    if (peers.empty()) {
        std::cerr << "[Downloader] No peers for file.\n";
        return false;
    }

    // 2) Query bitfields
    std::vector<std::string> bitfields;
    int maxPieces = 0;
    for (auto &p: peers) {
        std::string bf = fetchBitfield(p, groupId, fileName);
        if (!bf.empty()) {
            bitfields.push_back(bf);
            if ((int)bf.size() > maxPieces) maxPieces = (int)bf.size();
        } else {
            bitfields.push_back("");
        }
    }
    // Prefer metadata piece count if available
    if (haveMeta) maxPieces = metaPieces;
    std::cout << "[Downloader] maxPieces (target): " << maxPieces << "\n";
    if (maxPieces == 0) {
        std::cerr << "[Downloader] Could not determine piece count.\n";
        return false;
    }

    // 3) Rarest-first: compute availability count for each piece
    std::vector<int> availability(maxPieces, 0);
    for (const auto &bf: bitfields) {
        for (int i=0;i<(int)bf.size();++i) if (bf[i]=='1') availability[i]++;
    }

    // 4) Build piece queue sorted by rarity (ascending)
    std::vector<int> pieces; pieces.reserve(maxPieces);
    for (int i=0;i<maxPieces;i++) if (availability[i]>0) pieces.push_back(i);
    std::sort(pieces.begin(), pieces.end(), [&](int a, int b){
        if (availability[a] != availability[b]) return availability[a] < availability[b];
        return a < b;
    });
    std::cout << "[Downloader] Pieces to download: " << pieces.size() << "\n";

    if (pieces.empty()) {
        std::cerr << "[Downloader] No downloadable pieces found.\n";
        return false;
    }

    // 5) Simple tit-for-tat metric: maintain throughput score per peer
    std::vector<double> peerScore(peers.size(), 1.0);

    std::mutex qmtx, scoreMtx;
    size_t idx = 0;
    std::atomic<int> completed{0};
    const int threadCount = 4;

    auto pickPeerForPiece = [&](int piece)->int{
        int best=-1; double bestScore=-1;
        for (size_t p=0;p<peers.size();++p) {
            if ((int)bitfields[p].size() > piece && bitfields[p][piece]=='1') {
                double s = peerScore[p];
                if (s > bestScore) { bestScore = s; best = (int)p; }
            }
        }
        return best;
    };

    std::vector<std::thread> workers;
    for (int t=0;t<threadCount;t++) {
        workers.emplace_back([&]{
            while (true) {
                int piece;
                {
                    std::lock_guard<std::mutex> lk(qmtx);
                    if (idx >= pieces.size()) break;
                    piece = pieces[idx++];
                }

                // Endgame: if last few pieces remain, try duplicate requests
                int peerIdx = pickPeerForPiece(piece);
                if (peerIdx < 0) { std::cout << "[Downloader] No peer has piece " << piece << "\n"; continue; }
                std::string outPath; double bps=0.0;
                if (downloadPieceFromPeer(peers[peerIdx], groupId, fileName, piece, outPath, bps)) {
                    bool okHash = true;
                    if (haveMeta && piece < (int)metaHashes.size())
                    {
                        // verify piece hash
                        unsigned char d[CC_SHA1_DIGEST_LENGTH];
                        CC_SHA1_CTX ctx; CC_SHA1_Init(&ctx);
                        int in = ::open(outPath.c_str(), O_RDONLY);
                        if (in >= 0)
                        {
                            char b[8192]; ssize_t n;
                            while ((n = read(in, b, sizeof(b))) > 0) CC_SHA1_Update(&ctx, b, (CC_LONG)n);
                            ::close(in);
                            CC_SHA1_Final(d, &ctx);
                            std::ostringstream hex;
                            hex.setf(std::ios::hex, std::ios::basefield);
                            // reuse helper
                            std::string got = [] (const unsigned char *dg, size_t ln){
                                static const char *hx = "0123456789abcdef"; std::string s; s.resize(ln*2);
                                for (size_t i=0;i<ln;i++){ s[2*i]=hx[(dg[i]>>4)&0xF]; s[2*i+1]=hx[dg[i]&0xF]; }
                                return s; }(d, CC_SHA1_DIGEST_LENGTH);
                            if (got != metaHashes[piece])
                            {
                                okHash = false;
                                std::cout << "[Downloader] Hash mismatch for piece " << piece << ". Retrying later.\n";
                                // remove bad temp
                                unlink(outPath.c_str());
                            }
                        }
                    }
                    if (!okHash) {
                        // requeue piece for another try
                        std::lock_guard<std::mutex> lk(qmtx);
                        pieces.push_back(piece);
                        // slight penalty
                        std::lock_guard<std::mutex> sk(scoreMtx);
                        peerScore[peerIdx] *= 0.8;
                        continue;
                    }
                    {
                        std::lock_guard<std::mutex> sk(scoreMtx);
                        // EWMA style boost to peer score
                        peerScore[peerIdx] = 0.7*peerScore[peerIdx] + 0.3*(bps/1024.0);
                    }
                    completed++;
                } else {
                    // slight penalty
                    std::lock_guard<std::mutex> sk(scoreMtx);
                    peerScore[peerIdx] *= 0.9;
                }
            }
        });
    }
    for (auto &th: workers) th.join();

    // Assemble output
    std::cout << "[Downloader] Assembling final file...\n";
    bool ok = assembleFile(groupId, fileName, destPath, maxPieces);
    if (ok) {
        std::cout << "[Downloader] Download completed: " << destPath << "/" << fileName << "\n";
    }
    return ok;
}
