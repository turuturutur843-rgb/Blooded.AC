#pragma once

#include <filesystem>
#include <memory>
#include <string>

namespace BloodedVR {
    class Fetch {
    public:
        struct Files {
            std::filesystem::path scenery;
            std::string words;
            std::filesystem::path sound;
            bool hasSound = false;
        };

        explicit Fetch(const std::string& show);
        ~Fetch();
        Fetch(const Fetch&) = delete;
        Fetch& operator=(const Fetch&) = delete;

        bool Downloading() const;
        bool Done(Files& files) const;

    private:
        struct Body;

        static void Run(const std::shared_ptr<Body>& body, const std::string& show);

        std::shared_ptr<Body> body;
    };
}
