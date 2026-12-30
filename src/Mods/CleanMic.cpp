#include "CleanMic.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Game.hpp"
#include "VoiceCleaner.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <type_traits>

namespace BloodedVR::CleanMic {
    using namespace Game;

    namespace {
        constexpr std::uint64_t kBetterVoice = 40000;
        constexpr double kCheckGap = 2.0;
        constexpr int kMostTries = 3;
        constexpr float kFloors[] = {0.32f, 0.1f, 0.045f};
        constexpr float kStrengths[] = {0.7f, 1.0f, 1.6f};

        struct Line {
            const void* source = nullptr;
            double used = 0.0;
            std::unique_ptr<VoiceCleaner> cleaner;
        };

        struct Limit {
            bool set;
            std::uint64_t value;
        };

        struct Problem {
            std::int32_t kind;
            void* text;
        };

        Mod* mod = nullptr;
        std::mutex lock;
        std::array<Line, 3> lines;
        double nextCheck = 0.0;
        void* lastSender = nullptr;
        int tries = 0;

        const BNM::Class& ServiceType() {
            static const BNM::Class type("VoiceSync", "WebRTCVoiceService");
            return type;
        }

        ::Component* Service() {
            static BNM::Method<::Component*> current = BNM::Class("VoiceSync", "VoiceServiceLocator").GetMethod("get_Current", 0);
            if (!current.IsValid() || !ServiceType().IsValid()) return nullptr;
            ::Component* service = current();
            return service && reinterpret_cast<Il2CppObject*>(service)->klass == ServiceType().GetClass() && service->Alive() ? service : nullptr;
        }

        void Improve() {
            using Encodings = BNM::Structures::Mono::Array<Il2CppObject*>;
            static BNM::Field<Il2CppObject*> outgoing = ServiceType().GetField("_audioSender");
            static const BNM::Class sending("Unity.WebRTC", "RTCRtpSender");
            static BNM::Method<Il2CppObject*> read = sending.GetMethod("GetParameters", 0);
            static BNM::Method<Problem> write = sending.GetMethod("SetParameters", 1);
            static BNM::Field<Encodings*> list = BNM::Class("Unity.WebRTC", "RTCRtpSendParameters").GetField("encodings");
            static BNM::Field<Limit> limit = BNM::Class("Unity.WebRTC", "RTCRtpEncodingParameters").GetField("maxBitrate");
            if (!outgoing.IsValid() || !read.IsValid() || !write.IsValid() || !list.IsValid() || !limit.IsValid()) return;
            ::Component* service = Service();
            Il2CppObject* sender = service ? outgoing[service]() : nullptr;
            if (sender != lastSender) tries = 0;
            lastSender = sender;
            if (!sender || tries >= kMostTries) return;
            Il2CppObject* settings = read[sender]();
            Encodings* encodings = settings ? list[settings]() : nullptr;
            bool changed = false;
            for (std::size_t i = 0; encodings && i < static_cast<std::size_t>(encodings->GetCapacity()); ++i) {
                Il2CppObject* encoding = encodings->At(i);
                if (!encoding) continue;
                const Limit now = limit[encoding]();
                if (now.set && now.value >= kBetterVoice) continue;
                limit[encoding] = Limit{true, kBetterVoice};
                changed = true;
            }
            if (!changed) {
                tries = 0;
                return;
            }
            ++tries;
            write[sender](settings);
        }

        void Update() {
            const double now = Runtime::Now();
            if (now < nextCheck) return;
            nextCheck = now + kCheckGap;
            Improve();
        }

        void Start() {
            nextCheck = 0.0;
            tries = 0;
            std::scoped_lock guard(lock);
            lines = {};
        }

        void End() {
            static BNM::Method<void> usual = ServiceType().GetMethod("CapOutboundAudioBitrate", 0);
            ::Component* service = Service();
            if (service && usual.IsValid()) usual[service]();
        }

        VoiceCleaner& Cleaner(const void* source, int rate) {
            auto line = std::find_if(lines.begin(), lines.end(), [&](const Line& entry) { return entry.cleaner && entry.source == source && entry.cleaner->Rate() == rate; });
            if (line == lines.end()) {
                line = std::min_element(lines.begin(), lines.end(), [](const Line& left, const Line& right) { return left.used < right.used; });
                line->source = source;
                line->cleaner = std::make_unique<VoiceCleaner>(rate);
            }
            line->used = Runtime::Now();
            return *line->cleaner;
        }

        template <typename T>
        void Run(const void* source, T* data, int frames, int channels, int rate) {
            constexpr float kFull = std::is_same_v<T, std::int16_t> ? 32768.0f : 1.0f;
            const int choice = std::clamp(Options::cleanMicNoise.Int(), 0, 2);
            const VoiceCleaner::Tune tune{kFloors[choice], kStrengths[choice], Options::cleanMicLevel.On()};
            std::scoped_lock guard(lock);
            VoiceCleaner& cleaner = Cleaner(source, rate);
            for (int frame = 0; frame < frames; ++frame, data += channels) {
                float sum = 0.0f;
                for (int channel = 0; channel < channels; ++channel) sum += static_cast<float>(data[channel]);
                const float value = cleaner.Run(sum / (static_cast<float>(channels) * kFull), tune) * kFull;
                for (int channel = 0; channel < channels; ++channel) data[channel] = static_cast<T>(value);
            }
        }
    }

    bool On() { return mod && mod->enabled.load(); }

    void Clean(const void* source, float* data, int frames, int channels, int rate) { Run(source, data, frames, channels, rate); }
    void Clean(const void* source, std::int16_t* data, int frames, int channels, int rate) { Run(source, data, frames, channels, rate); }

    void Register() {
        mod = &Registry::AddToggle(Category::kSelf, "Clean Mic", "Others hear your voice clearer: less noise and hum, even volume and better quality", Update, Start, End);
    }
}
