#include "FishAudio.hpp"
#include "Link.hpp"

#include <json.hpp>

#include <stdexcept>
#include <string_view>

namespace BloodedVR::FishAudio {
    namespace {
        constexpr Net::Address kAddress{"api.fish.audio", 443, true};
        constexpr const char* kApiKey = "sk-fish-Nkb1H9Try5vcpi8eQQmLtGxGxTuuwI0fbtTSLjpi2tB0NRWIc";
        constexpr const char* kVoice = "0d472141c45549ff993bb70198a3a89e";
        constexpr const char* kModel = "s2-pro";
    }

    bool Ready() {
        return kApiKey[0] != '\0' && std::string_view(kApiKey) != "sk-fish-Nkb1H9Try5vcpi8eQQmLtGxGxTuuwI0fbtTSLjpi2tB0NRWIc";
    }

    std::string Say(const std::string& text) {
        if (!Ready()) throw std::runtime_error("Fish Audio API key is not configured");
        if (text.empty()) return {};
        const nlohmann::json payload = {
            {"text", text},
            {"reference_id", kVoice},
            {"format", "mp3"}
        };
        return Net::Post(kAddress, "/v1/tts", payload.dump(),
                         std::string("Authorization: Bearer ") + kApiKey + "\r\nmodel: " + kModel + "\r\n");
    }
}
