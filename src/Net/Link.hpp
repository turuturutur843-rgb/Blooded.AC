#pragma once

#include "Socket.hpp"

#include <random>
#include <string>
#include <vector>

namespace BloodedVR::Net {
    std::string Post(const Address& address, const std::string& path, const std::string& body);
    std::string Post(const Address& address, const std::string& path, const std::string& body, const std::string& headers);

    class Link {
    public:
        Link(const Address& address, const std::string& path);

        void Send(const std::string& text);
        void SendBinary(const std::string& data);
        void Ping();
        std::vector<std::string> Receive();
        std::vector<std::string> ReceiveBinary();
        double LastHeard() const { return heard; }

    private:
        void Write(unsigned char code, const std::string& data);
        bool Take(std::vector<std::string>& messages);
        std::vector<std::string> binaryMessages;

        Socket socket;
        std::string inbox;
        std::string partial;
        std::mt19937 random{std::random_device{}()};
        double heard = 0.0;
        bool ended = false;
    };
}
