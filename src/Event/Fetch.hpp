#pragma once

#include <filesystem>
#include <memory>
#include <string>

namespace BloodedVR {
    class Fetch {
    public:
        enum class SoundState { Waiting, Ready, None };

        struct Files {
            std::filesystem::path scenery;
            std::string words;
        };

        explicit Fetch(const std::string& show);
        ~Fetch();
        Fetch(const Fetch&) = delete;
        Fetch& operator=(const Fetch&) = delete;

        bool Downloading() const;
        bool Done(Files& files) const;
        SoundState Sound(std::filesystem::path& file) const;

    private:
        struct Body;

        static void Run(const std::shared_ptr<Body>& body, const std::string& show);

        std::shared_ptr<Body> body;
    };
}
