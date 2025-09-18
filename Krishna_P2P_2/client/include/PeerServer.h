#pragma once

#include <string>
#include <pthread.h>

class PeerServer
{
public:
    PeerServer(int port);
    void start();
    void stop();
    int getPort() const;

public:
    int listenFd;
    int port;
    bool running;
    pthread_t serverThread;

    static void *listenLoop(void *arg);
    static void *handleRequest(void *connFdPtr);
};