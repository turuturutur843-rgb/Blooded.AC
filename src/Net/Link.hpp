#pragma once

#include "Socket.hpp"

#include <cstddef>
#include <filesystem>
#include <functional>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

namespace BloodedVR::Net {
    struct Refused : std::runtime_error {
        explicit Refused(const std::string& line);
        int code = 0;
    };

    struct Expected {
        std::size_t size = 0;
        std::string sha256;
    };

    void Download(const Address& address, const std::string& path, const std::filesystem::path& file,
                  const Expected& expected, const std::function<bool(std::size_t done)>& progress);
    std::string Get(const Address& address, const std::string& path);
    void Save(const Address& address, const std::string& path, const std::filesystem::path& file, std::size_t most);
    std::string Post(const Address& address, const std::string& path, const std::string& body);
    std::string Post(const Address& address, const std::string& path, const std::string& body, const std::string& headers);

    class Link {
    public:
        Link(const Address& address, const std::string& path);

        void Send(const std::string& text);
        void SendBinary(const std::string& data);
        void Ping();
        void SetWait(int milliseconds);
        std::vector<std::string> Receive();
        std::vector<std::string> ReceiveBinary();
        double LastHeard() const { return heard; }

    private:
        void Write(unsigned char code, const std::string& data);
        bool Take(std::vector<std::string>& messages);

        Socket socket;
        std::string inbox;
        std::string partial;
        std::string binaryPartial;
        std::vector<std::string> binaries;
        std::mt19937 random{std::random_device{}()};
        double heard = 0.0;
        bool ended = false;
    };
}
