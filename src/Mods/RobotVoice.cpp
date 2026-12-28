#include "RobotVoice.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <string_view>

extern "C" {
#include <flite.h>
cst_voice* register_cmu_us_rms(const char* folder);
}

namespace BloodedVR::RobotVoice {
    namespace {
        constexpr double kPeak = 30000.0;
        constexpr double kLoudness = 6000.0;
        constexpr double kMostGain = 8.0;
        constexpr double kKnee = 0.7;

        struct Spoken {
            const char* word;
            std::initializer_list<const char*> sounds;
        };

        constexpr Spoken kSpoken[] = {
            {"burger", {"b", "er1", "g", "ih0", "r"}},
            {"burgers", {"b", "er1", "g", "ih0", "r", "z"}},
            {"hamburger", {"hh", "ae1", "m", "b", "er0", "g", "ih0", "r"}},
            {"hamburgers", {"hh", "ae1", "m", "b", "er0", "g", "ih0", "r", "z"}},
            {"cheeseburger", {"ch", "iy1", "z", "b", "er0", "g", "ih0", "r"}},
            {"umbrella", {"ah", "m", "b", "r", "eh1", "l", "ah"}},
            {"banana", {"b", "ah", "n", "ae1", "n", "ah"}},
            {"bananas", {"b", "ah", "n", "ae1", "n", "ah", "z"}},
            {"megalodon", {"m", "eh1", "g", "ah", "l", "ah", "d", "aa", "n"}},
            {"gyro", {"jh", "ay1", "r", "ow0"}},
            {"goop", {"g", "uw1", "p"}},
            {"goopy", {"g", "uw1", "p", "iy0"}},
            {"alien", {"ey1", "l", "iy0", "ah", "n"}},
            {"blaster", {"b", "l", "ae1", "s", "t", "er0"}},
            {"teleporter", {"t", "eh1", "l", "ah", "p", "er0", "t", "er0"}},
            {"teleport", {"t", "eh1", "l", "ah", "p", "ao1", "r", "t"}},
            {"flashbang", {"f", "l", "ae1", "sh", "b", "ae2", "ng"}},
            {"boomerang", {"b", "uw1", "m", "er0", "ae2", "ng"}},
            {"crossbow", {"k", "r", "ao1", "s", "b", "ow2"}},
            {"crowbar", {"k", "r", "ow1", "b", "aa2", "r"}},
            {"dynamite", {"d", "ay1", "n", "ah", "m", "ay2", "t"}},
            {"flamethrower", {"f", "l", "ey1", "m", "th", "r", "ow", "er0"}},
            {"grenade", {"g", "r", "ah", "n", "ey1", "d"}},
            {"meatball", {"m", "iy1", "t", "b", "ao2", "l"}},
            {"sheriff", {"sh", "eh1", "r", "ih0", "f"}},
            {"sheriffs", {"sh", "eh1", "r", "ih0", "f", "s"}},
            {"gorilla", {"g", "er0", "ih", "l", "ah1"}},
            {"kitten", {"k", "ih1", "t", "ah", "n"}},
            {"shark", {"sh", "aa1", "r", "k"}},
            {"sword", {"s", "ao1", "r", "d"}},
            {"swords", {"s", "ao1", "r", "d", "z"}},
            {"vhs", {"v", "iy1", "ey2", "ch", "eh1", "s"}},
            {"dna", {"d", "iy1", "eh2", "n", "ey1"}},
            {"c4", {"s", "iy1", "f", "ao1", "r"}},
            {"d20", {"d", "iy1", "t", "w", "eh1", "n", "t", "iy0"}},
            {"trex", {"t", "iy1", "r", "eh1", "k", "s"}},
            {"rubber", {"r", "ah1", "b", "er0"}},
            {"duckie", {"d", "ah1", "k", "iy0"}},
            {"coconut", {"k", "ow1", "k", "ah", "n", "ah2", "t"}},
            {"broccoli", {"b", "r", "aa1", "k", "ah", "l", "iy0"}},
            {"flashlight", {"f", "l", "ae1", "sh", "l", "ay2", "t"}},
            {"hoverboard", {"hh", "ah1", "v", "er0", "b", "ao2", "r", "d"}},
            {"boombox", {"b", "uw1", "m", "b", "aa2", "k", "s"}},
            {"pogo", {"p", "ow1", "g", "ow0"}},
            {"sais", {"s", "ay1", "z"}},
            {"xmas", {"k", "r", "ih1", "s", "m", "ah0", "s"}},
            {"metal", {"m", "eh1", "t", "ah0", "l"}},
            {"years", {"y", "ih1", "r", "z"}},
            {"new", {"n", "uw1"}},
            {"pet", {"p", "eh1", "t"}},
        };

        void Teach(cst_voice* voice) {
            if (!voice || !feat_present(voice->features, "lexicon")) return;
            cst_lexicon* const lexicon = val_lexicon(feat_val(voice->features, "lexicon"));
            for (const Spoken& entry : kSpoken) {
                cst_val* sounds = nullptr;
                for (const char* sound : entry.sounds) sounds = cons_val(string_val(sound), sounds);
                cst_val* const word = cons_val(string_val(entry.word), cons_val(string_val("nil"), val_reverse(sounds)));
                lexicon->lex_addenda = cons_val(word, lexicon->lex_addenda);
            }
        }

        std::string Readable(const std::string& text) {
            std::string source = text;
            if (source.starts_with("item_")) source.erase(0, 5);
            std::string result;
            for (const char c : source) {
                const auto letter = static_cast<unsigned char>(c);
                const bool spoken = letter < 128 && (std::isalnum(letter) || std::string_view(" .,?!'-").find(c) != std::string_view::npos);
                const char next = c == '_' ? ' ' : spoken ? c : ' ';
                if (next != ' ' || (!result.empty() && result.back() != ' ')) result += next;
            }
            return std::any_of(result.begin(), result.end(), [](char c) { return std::isalnum(static_cast<unsigned char>(c)); }) ? result : std::string();
        }

        std::vector<std::int16_t> Louder(const short* samples, int count) {
            double power = 0.0;
            int voiced = 0;
            for (int i = 0; i < count; ++i) {
                if (std::abs(samples[i]) < 300) continue;
                power += static_cast<double>(samples[i]) * samples[i];
                ++voiced;
            }
            const double gain = voiced ? std::min(kMostGain, kLoudness / std::sqrt(power / voiced)) : 1.0;
            std::vector<std::int16_t> result;
            result.reserve(static_cast<std::size_t>(count));
            for (int i = 0; i < count; ++i) {
                const double value = samples[i] * gain / kPeak;
                const double size = std::abs(value);
                const double soft = size <= kKnee ? size : kKnee + (1.0 - kKnee) * std::tanh((size - kKnee) / (1.0 - kKnee));
                result.push_back(static_cast<std::int16_t>(std::copysign(soft, value) * kPeak));
            }
            return result;
        }
    }

    std::vector<std::int16_t> Say(const std::string& text) {
        const std::string words = Readable(text);
        if (words.empty()) return {};
        static std::mutex lock;
        std::scoped_lock guard(lock);
        static cst_voice* const voice = [] {
            flite_init();
            cst_voice* const made = register_cmu_us_rms(nullptr);
            Teach(made);
            return made;
        }();
        if (!voice) return {};
        const std::unique_ptr<cst_wave, decltype(&delete_wave)> wave(flite_text_to_wave(words.c_str(), voice), delete_wave);
        if (!wave || wave->num_samples <= 0 || wave->num_channels != 1 || wave->sample_rate != kRate) return {};
        return Louder(wave->samples, wave->num_samples);
    }
}
