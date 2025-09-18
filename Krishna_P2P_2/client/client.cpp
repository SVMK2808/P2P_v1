#include "include/ClientSession.h"
#include <iostream>

int main(int argc, char *argv[])
{
    if (argc != 3)
    {
        std::cerr << "Usage: ./client <IP>:<PORT> tracker_info.txt\n";
        return 1;
    }

    try
    {
        std::string trackerAddr = argv[1];
        std::string trackerFile = argv[2];

        ClientSession session(trackerAddr, trackerFile);
        session.start();
    }
    catch (const std::exception &e)
    {
        std::cerr << "Client failed : " << e.what() << "\n";
    }
    return 0;
}