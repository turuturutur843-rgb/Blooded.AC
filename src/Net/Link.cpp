#include "Link.hpp"
#include "Core.hpp"
#include "Sha256.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <optional>
#include <stdexcept>
#include <utility>

namespace BloodedVR::Net {
    namespace {
        constexpr double kAnswerWait = 15.0;
        constexpr std::size_t kLargest = 16 << 20;
        constexpr const char* kKey = "SGFtYnVyYnVyTWVudUtleQ==";
        constexpr unsigned char kText = 1;
        constexpr unsigned char kBinary = 2;
        constexpr unsigned char kClose = 8;
        constexpr unsigned char kPing = 9;
        constexpr unsigned char kPong = 10;

        struct Answer {
            Socket& socket;
            std::string data;
            double limit = Runtime::Now() + kAnswerWait;
            bool open = true;

            void More() {
                if (Runtime::Now() > limit) throw std::runtime_error("The server did not answer");
                if (data.size() > kLargest) throw std::runtime_error("The server sent too much");
                open = open && socket.Read(data);
            }

            std::string Until(const std::string& end) {
                std::size_t at = data.find(end);
                while (at == std::string::npos) {
                    if (!open) throw std::runtime_error("The server hung up");
                    More();
                    at = data.find(end);
                }
                std::string found = data.substr(0, at);
                data.erase(0, at + end.size());
                return found;
            }

            std::string Bytes(std::size_t count) {
                if (count > kLargest) throw std::runtime_error("The server sent too much");
                while (data.size() < count) {
                    if (!open) throw std::runtime_error("The server hung up");
                    More();
                }
                std::string found = data.substr(0, count);
                data.erase(0, count);
                return found;
            }
        };

        std::string Lower(std::string text) {
            for (char& letter : text) letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
            return text;
        }

        std::optional<std::string> Header(const std::string& head, const std::string& name) {
            const std::string all = Lower(head);
            const std::size_t at = all.find("\r\n" + name + ":");
            if (at == std::string::npos) return std::nullopt;
            const std::size_t start = all.find_first_not_of(' ', at + name.size() + 3);
            return start == std::string::npos ? "" : all.substr(start, all.find("\r\n", start) - start);
        }

        std::string Start(const char* method, const Address& address, const std::string& path) {
            return std::string(method) + " " + path + " HTTP/1.1\r\nHost: " + address.host + "\r\nUser-Agent: Blooded.AC\r\n";
        }
    }

    Refused::Refused(const std::string& line)
            : std::runtime_error("The server refused: " + line), code(line.size() > 9 ? std::atoi(line.c_str() + 9) : 0) {}

    std::string Get(const Address& address, const std::string& path) {
        Socket socket(address);
        socket.Write(Start("GET", address, path) + "Connection: close\r\n\r\n");
        Answer answer{socket};
        const std::string head = answer.Until("\r\n\r\n");
        const std::size_t first = head.find(' ');
        const int status = first == std::string::npos ? 0 : std::atoi(head.c_str() + first + 1);
        std::string whole;
        if (const auto size = Header(head, "content-length")) {
            whole = answer.Bytes(std::strtoull(size->c_str(), nullptr, 10));
        } else if (Header(head, "transfer-encoding").value_or("").find("chunked") == std::string::npos) {
            while (answer.open) answer.More();
            whole = std::move(answer.data);
        } else {
            while (const std::size_t size = std::strtoull(answer.Until("\r\n").c_str(), nullptr, 16)) {
                whole += answer.Bytes(size);
                answer.Until("\r\n");
                if (whole.size() > kLargest) throw std::runtime_error("The server sent too much");
            }
        }
        if (status < 200 || status >= 300) throw Refused(head.substr(0, head.find("\r\n")));
        return whole;
    }

    void Save(const Address& address, const std::string& path, const std::filesystem::path& file, std::size_t most) {
        const std::string bytes = Get(address, path);
        if (bytes.size() > most) throw std::runtime_error("The server sent too much");
        std::ofstream stream(file, std::ios::binary | std::ios::trunc);
        if (!stream) throw std::runtime_error("Could not create the downloaded sound file");
        stream.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        stream.close();
        if (!stream) throw std::runtime_error("Could not save the downloaded sound file");
    }

    std::string Post(const Address& address, const std::string& path, const std::string& body) {
        Socket socket(address);
        socket.Write(Start("POST", address, path) + "Content-Type: application/json\r\nConnection: close\r\nContent-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body);
        Answer answer{socket};
        const std::string head = answer.Until("\r\n\r\n");
        if (const auto size = Header(head, "content-length")) return answer.Bytes(std::strtoull(size->c_str(), nullptr, 10));
        if (Header(head, "transfer-encoding").value_or("").find("chunked") == std::string::npos) {
            while (answer.open) answer.More();
            return answer.data;
        }
        std::string whole;
        while (const std::size_t size = std::strtoull(answer.Until("\r\n").c_str(), nullptr, 16)) {
            whole += answer.Bytes(size);
            answer.Until("\r\n");
            if (whole.size() > kLargest) throw std::runtime_error("The server sent too much");
        }
        return whole;
    }

    std::string Post(const Address& address, const std::string& path, const std::string& body, const std::string& headers) {
        Socket socket(address);
        socket.Write(Start("POST", address, path) + "Content-Type: application/json\r\n" + headers + "Connection: close\r\nContent-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body);
        Answer answer{socket, {}, Runtime::Now() + 45.0};
        const std::string head = answer.Until("\r\n\r\n");
        const std::size_t first = head.find(' ');
        const int status = first == std::string::npos ? 0 : std::atoi(head.c_str() + first + 1);
        std::string whole;
        if (const auto size = Header(head, "content-length")) {
            whole = answer.Bytes(std::strtoull(size->c_str(), nullptr, 10));
        } else if (Header(head, "transfer-encoding").value_or("").find("chunked") == std::string::npos) {
            while (answer.open) answer.More();
            whole = std::move(answer.data);
        } else {
            while (const std::size_t size = std::strtoull(answer.Until("\r\n").c_str(), nullptr, 16)) {
                whole += answer.Bytes(size);
                answer.Until("\r\n");
                if (whole.size() > kLargest) throw std::runtime_error("The server sent too much");
            }
        }
        if (status < 200 || status >= 300) throw std::runtime_error("HTTP " + std::to_string(status) + ": " + whole.substr(0, 240));
        return whole;
    }

    void Download(const Address& address, const std::string& path, const std::filesystem::path& file,
                  const Expected& expected, const std::function<bool(std::size_t)>& progress) {
        Socket socket(address);
        socket.Write(Start("GET", address, path) + "Connection: close\r\n\r\n");
        Answer answer{socket};
        const std::string head = answer.Until("\r\n\r\n");
        const std::size_t first = head.find(' ');
        const int status = first == std::string::npos ? 0 : std::atoi(head.c_str() + first + 1);
        if (status < 200 || status >= 300) throw std::runtime_error("HTTP " + std::to_string(status));
        if (const auto size = Header(head, "content-length")) {
            if (std::strtoull(size->c_str(), nullptr, 10) != expected.size) throw std::runtime_error("The event file has the wrong size");
        }
        const bool chunked = Header(head, "transfer-encoding").value_or("").find("chunked") != std::string::npos;
        std::ofstream stream(file, std::ios::binary | std::ios::trunc);
        if (!stream) throw std::runtime_error("Could not create the event file");
        Sha256 sum;
        std::size_t done = 0;
        const auto consume = [&](std::size_t amount) {
            while (amount > 0) {
                if (answer.data.empty()) {
                    if (!answer.open) throw std::runtime_error("The event download ended early");
                    answer.More();
                    continue;
                }
                const std::size_t part = std::min(amount, answer.data.size());
                stream.write(answer.data.data(), static_cast<std::streamsize>(part));
                if (!stream) throw std::runtime_error("There is no space left for the event file");
                sum.Add(answer.data.data(), part);
                answer.data.erase(0, part);
                done += part;
                amount -= part;
                if (!progress(done)) throw std::runtime_error("The event download was stopped");
            }
        };
        if (chunked) {
            while (true) {
                const std::string sizeLine = answer.Until("\r\n");
                const std::uint64_t size = std::strtoull(sizeLine.c_str(), nullptr, 16);
                if (size == 0) {
                    answer.Until("\r\n");
                    break;
                }
                if (size > expected.size - done) throw std::runtime_error("The event file is too large");
                consume(static_cast<std::size_t>(size));
                answer.Until("\r\n");
            }
        } else {
            consume(expected.size);
        }
        stream.close();
        if (!stream || done != expected.size || sum.Finish() != expected.sha256) {
            std::error_code ignored;
            std::filesystem::remove(file, ignored);
            throw std::runtime_error("The event file arrived damaged");
        }
    }


    Link::Link(const Address& address, const std::string& path) : socket(address) {
        socket.Write(Start("GET", address, path) + "Upgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: " + kKey + "\r\n\r\n");
        Answer answer{socket};
        const std::string head = answer.Until("\r\n\r\n");
        if (head.find(" 101") != 8) throw std::runtime_error("The server refused: " + head.substr(0, head.find("\r\n")));
        inbox = answer.data;
        heard = Runtime::Now();
    }

    void Link::Write(unsigned char code, const std::string& data) {
        std::string frame;
        frame += static_cast<char>(0x80 | code);
        const std::size_t size = data.size();
        const int wide = size < 126 ? 0 : size < 65536 ? 2 : 8;
        frame += static_cast<char>(0x80 | (wide == 0 ? size : wide == 2 ? 126 : 127));
        for (int i = wide - 1; i >= 0; --i) frame += static_cast<char>(static_cast<std::uint64_t>(size) >> (8 * i) & 0xFF);
        const std::uint32_t mask = random();
        for (int i = 0; i < 4; ++i) frame += static_cast<char>(mask >> (8 * i) & 0xFF);
        for (std::size_t i = 0; i < size; ++i) frame += static_cast<char>(data[i] ^ static_cast<char>(mask >> (8 * (i % 4)) & 0xFF));
        socket.Write(frame);
    }

    void Link::Send(const std::string& text) { Write(kText, text); }
    void Link::SendBinary(const std::string& data) { Write(kBinary, data); }

    void Link::Ping() { Write(kPing, ""); }
    void Link::SetWait(int milliseconds) { socket.SetReadWait(milliseconds); }

    bool Link::Take(std::vector<std::string>& messages) {
        const auto byte = [this](std::size_t at) { return static_cast<unsigned char>(inbox[at]); };
        if (inbox.size() < 2) return false;
        const bool last = byte(0) & 0x80;
        const unsigned char code = byte(0) & 0x0F;
        std::uint64_t size = byte(1) & 0x7F;
        const std::size_t wide = size == 126 ? 2 : size == 127 ? 8 : 0;
        if (inbox.size() < 2 + wide) return false;
        if (wide > 0) size = 0;
        for (std::size_t i = 0; i < wide; ++i) size = size << 8 | byte(2 + i);
        if (size > kLargest || partial.size() > kLargest) throw std::runtime_error("The server sent too much");
        if (inbox.size() < 2 + wide + size) return false;
        const std::string data = inbox.substr(2 + wide, size);
        inbox.erase(0, 2 + wide + size);
        if (code == kClose) {
            ended = true;
            return false;
        }
        if (code == kPing) Write(kPong, data);
        if (code == kBinary) {
            binaryPartial += data;
            if (last) binaries.push_back(std::exchange(binaryPartial, {}));
            return true;
        }
        if (code == 0 && !binaryPartial.empty()) {
            binaryPartial += data;
            if (last) binaries.push_back(std::exchange(binaryPartial, {}));
            return true;
        }
        if (code > kText) return true;
        partial += data;
        if (last) messages.push_back(std::exchange(partial, {}));
        return true;
    }

    std::vector<std::string> Link::Receive() {
        if (ended) throw std::runtime_error("The server closed the connection");
        const std::size_t before = inbox.size();
        if (!socket.Read(inbox)) ended = true;
        if (inbox.size() > before) heard = Runtime::Now();
        std::vector<std::string> messages;
        while (Take(messages)) {}
        return messages;
    }

    std::vector<std::string> Link::ReceiveBinary() {
        return std::exchange(binaries, {});
    }
}
