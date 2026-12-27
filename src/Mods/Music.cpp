#include "Music.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Drive.hpp"
#include "Frozen.hpp"
#include "Game.hpp"
#include "Instruments.hpp"
#include "ItemMods.hpp"
#include "Labels.hpp"
#include "Prefabs.hpp"
#include "Song.hpp"
#include "SpawnPace.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <stdexcept>

namespace BloodedVR::Music {
    using namespace Game;

    namespace {
        constexpr const char* kTheremin = "Play Theremin";
        constexpr const char* kUkulele = "Play Ukulele";
        constexpr const char* kSong = "Song Player";
        constexpr std::size_t kVoices = 4;
        constexpr std::size_t kMostSongs = 300;
        constexpr std::uintmax_t kLargestSong = 2 * 1024 * 1024;
        constexpr std::uintptr_t kNoteLabel = 5;
        constexpr double kStolenTime = 3.0;
        constexpr double kGiveUp = 5.0;
        constexpr double kTooLate = 0.2;
        constexpr float kSmoothing = 8.0f;
        constexpr float kReach = 0.65f;
        constexpr float kNear = 0.01f;

        enum class Play { None, Theremin, Ukulele, Song };

        struct Instrument {
            Ref<::Component> object;
            Ref<::Component> part;
            Ref<::Rigidbody> body;
            Instruments::Shape shape;
            double stolen = 0.0;
            double nextClaim = 0.0;
            double dropped = 0.0;
            double used = 0.0;
            int pitch = -1;
            bool filled = false;
            bool mine = false;
            bool ready = false;
        };

        struct Pluck {
            int pitch;
            float volume;
            double due;
        };

        struct Place {
            Vector3 head;
            Vector3 forward;
            float scale = 1.0f;

            Vector3 Point(float right, float up, float ahead) const {
                return head + (Vector3(forward.z, 0.0f, -forward.x) * right + Vector3(0.0f, up, 0.0f) + forward * ahead) * scale;
            }
        };

        struct Picker {
            int index = -1;

            bool Move(float share, std::size_t count) {
                const float exact = std::clamp(share, 0.0f, 1.0f) * static_cast<float>(count - 1);
                if (index >= 0 && index < static_cast<int>(count) && std::fabs(exact - static_cast<float>(index)) < 0.62f) return false;
                index = static_cast<int>(std::lround(exact));
                return true;
            }
        };

        std::array<Instrument, 1 + kVoices> band;
        std::deque<Pluck> plucks;
        std::deque<double> replaced;
        Play play = Play::None;
        Mod* thereminMod = nullptr;
        Mod* ukuleleMod = nullptr;
        Mod* songMod = nullptr;
        Picker picker;
        Vector3 forward;
        bool turning = false;
        double nextSpawn = 0.0;
        std::size_t cursor = 0;
        float pitchNow = 0.0f;
        float volumeNow = 0.0f;

        std::mutex lock;
        std::vector<std::string> names = Song::BuiltIn();
        std::map<std::string, std::filesystem::path> files;
        std::string picked = "Twinkle Twinkle";

        Song::Score score;
        std::vector<Song::Note> lead;
        std::size_t nextNote = 0;
        std::size_t leadNote = 0;
        double songAt = 0.0;
        double songClock = 0.0;
        double songAsked = 0.0;
        bool songStarted = false;

        const std::filesystem::path& Folder() {
            static const std::filesystem::path folder = Config::Folder() / "Songs";
            return folder;
        }

        std::string Picked() {
            std::scoped_lock guard(lock);
            return picked;
        }

        Mod* Current() { return play == Play::Theremin ? thereminMod : play == Play::Ukulele ? ukuleleMod : play == Play::Song ? songMod : nullptr; }

        void TurnOff(const std::string& why) {
            Mod* mod = Current();
            if (!mod) return;
            if (!why.empty()) Runtime::Notify(mod->name, why);
            Runtime::SetEnabled(*mod, false, false);
        }

        bool Wanted(std::size_t index) {
            const bool theremin = index == 0;
            if (play == Play::Song) return Options::songInstrument.Int() == 2 || (Options::songInstrument.Int() == 0) == theremin;
            return play == (theremin ? Play::Theremin : Play::Ukulele);
        }

        void Release(Instrument& one) {
            one.object.Set(nullptr);
            one.part.Set(nullptr);
            one.body.Set(nullptr);
            one.stolen = one.nextClaim = one.dropped = 0.0;
            one.pitch = -1;
            one.filled = one.mine = one.ready = false;
        }

        void Forget() {
            for (Instrument& one : band) Release(one);
            plucks.clear();
        }

        void Claim(Instrument& one, ::Component* object) {
            const double now = Runtime::Now();
            if (now < one.nextClaim) return;
            one.nextClaim = now + 0.2;
            Prefabs::Reclaim(object);
        }

        void Fill(Instrument& one, bool theremin, const Place& place) {
            const double now = Runtime::Now();
            nextSpawn = now + 0.06;
            ::Component* object = ItemMods::SpawnStyled(theremin ? "item_theremin" : "item_ukulele", place.Point(0.0f, -0.4f, 0.6f), Quaternion(), 0, 0, 0.0f);
            if (!object) {
                nextSpawn = now + 3.0;
                return;
            }
            one.object.Set(object);
            one.filled = true;
            one.part.Set(Instruments::Find(object, theremin));
            auto* body = reinterpret_cast<::Rigidbody*>(object->GetComponentInChildren(::Rigidbody::GetType(), true));
            if (body && body->Alive()) one.body.Set(body);
            if (theremin) pitchNow = volumeNow = 0.0f;
            NoColliders(object);
        }

        void Drop(Instrument& one, ::Component* object) {
            const double now = Runtime::Now();
            if (one.dropped == 0.0) one.dropped = now;
            if (Prefabs::Mine(object)) {
                Prefabs::Remove(object);
                Release(one);
            } else if (now - one.dropped > kGiveUp) {
                Release(one);
            } else {
                Claim(one, object);
            }
        }

        void Care(Instrument& one, ::Component* object, bool theremin) {
            const double now = Runtime::Now();
            one.dropped = 0.0;
            one.mine = Prefabs::Mine(object);
            if (!one.mine) {
                if (one.stolen == 0.0) one.stolen = now;
                Claim(one, object);
                if (now - one.stolen < kStolenTime) return;
                Release(one);
                replaced.push_back(now);
                return;
            }
            one.stolen = 0.0;
            ::Component* part = one.part.Get();
            ::Rigidbody* body = one.body.Get();
            if (one.ready || !part || !body || !Instruments::Ready(part)) return;
            one.shape = Instruments::Measure(part, body->GetTransform(), theremin);
            if (theremin) Instruments::TurnOn(part);
            one.ready = true;
        }

        void CheckBand(const Place& place) {
            const double now = Runtime::Now();
            cursor = (cursor + 1) % band.size();
            for (std::size_t i = 0; i < band.size(); ++i) {
                Instrument& one = band[i];
                ::Component* object = one.object.Get();
                if (one.filled && !object) {
                    Release(one);
                    if (Wanted(i)) replaced.push_back(now);
                }
                if (!Wanted(i)) {
                    if (object) Drop(one, object);
                } else if (object) {
                    Care(one, object, i == 0);
                    if (i == cursor && one.mine) {
                        NoColliders(object);
                        StopFalling(object);
                    }
                } else if (now >= nextSpawn && SpawnPace::Ready()) {
                    Fill(one, i == 0, place);
                }
            }
        }

        Place Stand(float delta) {
            Vector3 wanted = player->Head()->GetForward();
            wanted.y = 0.0f;
            if (wanted.sqrMagnitude() > 0.04f) {
                wanted = Vector3::Normalize(wanted);
                const float same = Vector3::Dot(forward, wanted);
                if (same < 0.82f) turning = true;
                else if (same > 0.985f) turning = false;
                if (turning) {
                    Vector3 blended = forward + (wanted - forward) * std::min(delta * 5.0f, 1.0f);
                    blended.y = 0.0f;
                    forward = blended.sqrMagnitude() > 0.04f ? Vector3::Normalize(blended) : wanted;
                }
            }
            if (forward.sqrMagnitude() < 0.5f) forward = Vector3(0.0f, 0.0f, 1.0f);
            const float scale = player->Scale();
            return {player->Head()->GetPosition() + player->Rigid()->GetVelocity() * delta, forward, std::isfinite(scale) && scale > 0.05f ? scale : 1.0f};
        }

        Vector3 Spot(bool theremin, const Place& place) {
            if (play == Play::Theremin) return place.Point(0.0f, -0.45f, 0.5f);
            if (play == Play::Ukulele) return place.Point(0.08f, -0.42f, 0.24f);
            const float side = Options::songInstrument.Int() == 2 ? 0.4f : 0.0f;
            return place.Point(theremin ? -side : side, -0.35f, 0.9f);
        }

        void MoveBand(const Place& place) {
            const Quaternion facing = Instruments::Yaw(place.forward);
            for (std::size_t i = 0; i < band.size(); ++i) {
                Instrument& one = band[i];
                ::Rigidbody* body = one.body.Get();
                if (!body || !one.mine || !one.ready || !Wanted(i)) continue;
                const Quaternion turn = facing * one.shape.rest;
                Steer(body, Spot(i == 0, place) - turn * one.shape.point, turn);
            }
        }

        void Sing(float pitch, float volume, float rush, float delta) {
            Instrument& one = band[0];
            ::Component* part = one.part.Get();
            if (!part || !one.mine || !one.ready || delta <= 0.0f) return;
            constexpr auto low = static_cast<float>(Song::kThereminLow);
            constexpr auto high = static_cast<float>(Song::kThereminHigh);
            const float height = (std::clamp(pitch, low, high) - low) / (high - low);
            const float wantedPitch = kNear + (1.0f - height) * kReach;
            const float loud = volume * Options::musicVolume.Float() / 100.0f;
            const float wantedVolume = loud > 0.01f ? 0.1f + std::min(loud, 1.0f) * 0.25f : 0.0f;
            const float follow = 1.0f - std::exp(-kSmoothing * delta);
            const float push = std::min(rush, 1.0f / follow - 1.0f);
            const float sentPitch = wantedPitch + (wantedPitch - pitchNow) * push;
            const float sentVolume = wantedVolume + (wantedVolume - volumeNow) * push;
            pitchNow += (sentPitch - pitchNow) * follow;
            volumeNow += (sentVolume - volumeNow) * follow;
            Instruments::SetHands(part, sentPitch, sentVolume);
            const float heard = 1.0f - std::clamp((pitchNow - kNear) / kReach, 0.0f, 1.0f);
            const float fade = pitchNow > kReach ? 1.0f - std::clamp((pitchNow - kReach) * 10.0f, 0.0f, 1.0f) : 1.0f;
            Instruments::Hear(part, 110.0f * std::exp2(heard * 4.0f), std::clamp((volumeNow - 0.1f) * 4.0f, 0.0f, 1.0f) * fade);
        }

        void Queue(int pitch, float volume) { plucks.push_back({pitch, volume, Runtime::Now()}); }

        void Strum() {
            const double now = Runtime::Now();
            while (!plucks.empty() && now - plucks.front().due > kTooLate) plucks.pop_front();
            if (plucks.empty()) return;
            const Pluck pluck = plucks.front();
            Instrument* voice = nullptr;
            for (std::size_t i = 1; i < band.size(); ++i) {
                Instrument& one = band[i];
                if (!one.mine || !one.ready || !one.part.Get()) continue;
                if (one.pitch == pluck.pitch) {
                    voice = &one;
                    break;
                }
                if (!voice || one.used < voice->used) voice = &one;
            }
            if (!voice || !Instruments::CanStrum()) return;
            plucks.pop_front();
            voice->used = now;
            voice->pitch = pluck.pitch;
            Instruments::Strum(voice->part.Get(), Song::Frequency(pluck.pitch), std::clamp(pluck.volume * Options::musicVolume.Float() / 100.0f, 0.0f, 1.0f));
        }

        bool Choose(float share, const std::vector<int>& ladder, bool left) {
            const bool first = picker.index < 0;
            if (!picker.Move(share, ladder.size())) return false;
            if (!first) XRInput::SendHapticImpulse(left ? Controller::CLeft : Controller::CRight, 0.15f, 0.01f);
            return true;
        }

        void ShowNote(int pitch, Vector3 hand, float scale) {
            Labels::Draw(kNoteLabel, Song::Name(pitch), hand + Vector3(0.0f, 0.13f * scale, 0.0f), 0.05f * scale, {1.0f, 1.0f, 1.0f});
        }

        void PlayTheremin(const Place& place, float delta) {
            const Vector3 hand = player->RightHand()->GetPosition();
            const float share = std::clamp((hand.y - place.head.y) / (0.65f * place.scale) + 0.92f, 0.0f, 1.0f);
            const auto ladder = Song::Ladder(Options::musicScale.Int(), Options::musicKey.Int(), Options::musicOctaves.Int());
            const bool slide = Options::musicScale.Int() == 5;
            Choose(share, ladder, false);
            const auto lowest = static_cast<float>(ladder.front());
            const float pitch = slide ? lowest + share * static_cast<float>(ladder.back() - ladder.front()) : static_cast<float>(ladder[picker.index]);
            const bool blocked = input.rawRightTrigger > 0.5f && !input.now.rightTrigger;
            const float volume = blocked ? 0.0f : std::clamp((input.rawRightTrigger - 0.1f) / 0.8f, 0.0f, 1.0f);
            Sing(pitch, volume, 1.0f, delta);
            ShowNote(static_cast<int>(std::lround(pitch)), hand, place.scale);
        }

        void PlayUkulele(const Place& place) {
            const Vector3 hand = player->LeftHand()->GetPosition();
            const float away = Vector3::Distance(hand, Spot(false, place)) / place.scale;
            const auto ladder = Song::Ladder(Options::musicScale.Int(), Options::musicKey.Int(), Options::musicOctaves.Int());
            Choose(1.0f - (away - 0.15f) / 0.45f, ladder, true);
            const int pitch = ladder[picker.index];
            if (input.Pressed(&Buttons::rightTrigger)) Queue(pitch, 1.0f);
            if (input.Pressed(&Buttons::rightGrip)) {
                for (const int note : Song::Chord(pitch, Options::musicScale.Int(), Options::musicKey.Int())) Queue(note, 0.8f);
            }
            ShowNote(pitch, hand, place.scale);
        }

        void StartSong() {
            nextNote = leadNote = 0;
            songAt = -0.4;
            songStarted = false;
            songAsked = Runtime::Now();
            songClock = songAsked;
            plucks.clear();
        }

        bool BandReady() {
            bool all = true;
            bool any = false;
            for (std::size_t i = 0; i < band.size(); ++i) {
                if (!Wanted(i)) continue;
                all = all && band[i].ready && band[i].mine;
                any = any || (band[i].ready && band[i].mine);
            }
            return all || (any && Runtime::Now() - songAsked > 5.0);
        }

        void SingSong(float delta) {
            if (lead.empty()) return;
            while (leadNote + 1 < lead.size() && lead[leadNote + 1].start <= songAt) ++leadNote;
            const Song::Note& note = lead[leadNote];
            const bool sounding = songAt >= note.start && songAt < note.start + note.length;
            const bool over = songAt >= note.start + note.length;
            const Song::Note& next = over && leadNote + 1 < lead.size() ? lead[leadNote + 1] : note;
            const auto pitch = static_cast<float>(Song::Fold(next.pitch, Song::kThereminLow + 3, Song::kThereminHigh - 2));
            Sing(pitch, sounding ? 0.5f + note.volume * 0.5f : 0.0f, 1.5f, delta);
        }

        void PlaySong(float delta) {
            const double now = Runtime::Now();
            const double passed = std::clamp(now - songClock, 0.0, 0.1);
            songClock = now;
            if (!songStarted) {
                if (!BandReady()) return;
                songStarted = true;
            }
            songAt += passed * Options::songTempo.Float() / 100.0;
            const int instrument = Options::songInstrument.Int();
            std::vector<Song::Note> chord;
            for (; nextNote < score.notes.size() && score.notes[nextNote].start <= songAt; ++nextNote) {
                const Song::Note& note = score.notes[nextNote];
                if (instrument == 1 || (instrument == 2 && !note.lead)) chord.push_back(note);
            }
            Song::Thin(chord, kVoices);
            for (const Song::Note& note : chord) Queue(Song::Fold(note.pitch, 48, 88), note.volume);
            if (instrument != 1) SingSong(delta);
            if (songAt < score.length + 0.8) return;
            if (Options::songRepeat.On()) StartSong();
            else TurnOff("");
        }

        void LoadSong() {
            const std::string name = Picked();
            std::filesystem::path path;
            {
                std::scoped_lock guard(lock);
                const auto found = files.find(name);
                if (found != files.end()) path = found->second;
            }
            if (path.empty()) {
                score = Song::Compose(name);
            } else {
                std::error_code error;
                const std::uintmax_t size = std::filesystem::file_size(path, error);
                if (error) throw std::runtime_error("the file is gone, press Reload Songs");
                if (size > kLargestSong) throw std::runtime_error("the file is too big");
                std::ifstream stream(path, std::ios::binary);
                const std::vector<std::uint8_t> data{std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
                score = Song::ReadMidi(data);
            }
            lead = Song::LeadLine(score);
        }

        void Begin(Play next) {
            play = next;
            picker.index = -1;
            plucks.clear();
            replaced.clear();
            nextSpawn = 0.0;
            forward = Vector3(0.0f, 0.0f, 0.0f);
            pitchNow = volumeNow = 0.0f;
        }

        void End(Play old) {
            if (play == old) play = Play::None;
            plucks.clear();
        }

        void Run() {
            const double now = Runtime::Now();
            const float delta = DeltaTime();
            if (!NetPlayer::Local()) {
                Forget();
                nextSpawn = now + 1.0;
                songAsked = songClock = now;
                return;
            }
            while (!replaced.empty() && now - replaced.front() > 60.0) replaced.pop_front();
            if (replaced.size() > 8) {
                replaced.clear();
                TurnOff("The game keeps taking the instrument away");
            }
            const Place place = Stand(delta);
            CheckBand(place);
            MoveBand(place);
            if (play == Play::Theremin) PlayTheremin(place, delta);
            else if (play == Play::Ukulele) PlayUkulele(place);
            else if (play == Play::Song) PlaySong(delta);
            Strum();
        }

        bool Supported(bool theremin) { return ItemMods::CanSpawn() && ItemMods::CanEdit() && Prefabs::CanDelete() && Instruments::Supported(theremin); }
    }

    std::vector<std::string> Songs() {
        std::scoped_lock guard(lock);
        return names;
    }

    bool Playing(const std::string& song) { return songMod && songMod->enabled.load() && Picked() == song; }

    void Toggle(const std::string& song) {
        Runtime::Post([song] {
            if (!songMod->available.load()) return Runtime::Notify("Not in this game version", kSong);
            const bool stop = Playing(song);
            if (songMod->enabled.load()) Runtime::SetEnabled(*songMod, false, false);
            if (stop) return;
            {
                std::scoped_lock guard(lock);
                picked = song;
            }
            Runtime::SetEnabled(*songMod, true, false);
        });
    }

    void Reload() {
        std::error_code error;
        std::filesystem::create_directories(Folder(), error);
        std::map<std::string, std::filesystem::path> found;
        std::vector<std::string> list = Song::BuiltIn();
        const std::size_t builtIn = list.size();
        for (std::filesystem::directory_iterator entry(Folder(), error), end; !error && entry != end && found.size() < kMostSongs; entry.increment(error)) {
            std::string kind = entry->path().extension().string();
            for (char& letter : kind) letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
            if (kind != ".mid" && kind != ".midi") continue;
            const std::string name = entry->path().stem().string();
            if (std::find(list.begin(), list.begin() + static_cast<std::ptrdiff_t>(builtIn), name) != list.begin() + static_cast<std::ptrdiff_t>(builtIn)) continue;
            if (found.emplace(name, entry->path()).second) list.push_back(name);
        }
        std::sort(list.begin() + static_cast<std::ptrdiff_t>(builtIn), list.end());
        std::scoped_lock guard(lock);
        names = std::move(list);
        files = std::move(found);
    }

    void Tick() {
        static bool looked = false;
        if (!looked) {
            looked = true;
            Reload();
        }
        const bool idle = play == Play::None && std::none_of(band.begin(), band.end(), [](const Instrument& one) { return one.filled; });
        if (idle) return;
        try {
            Run();
        } catch (const std::exception& error) {
            Forget();
            TurnOff(error.what());
        }
    }

    void Register() {
        thereminMod = &Registry::AddToggle(Category::kMusic, kTheremin, "Raise your right hand for higher notes, squeeze the right trigger to play", {},
                                           [] { Begin(Play::Theremin); }, [] { End(Play::Theremin); }, {kUkulele, kSong});
        ukuleleMod = &Registry::AddToggle(Category::kMusic, kUkulele, "Left hand picks the note, right trigger plucks it, right grip strums a chord", {},
                                          [] { Begin(Play::Ukulele); }, [] { End(Play::Ukulele); }, {kTheremin, kSong});
        songMod = &Registry::AddToggle(Category::kMusic, kSong, "Plays the picked song, everyone near you hears it", {},
                                       [] {
                                           try {
                                               LoadSong();
                                           } catch (const std::exception& error) {
                                               Runtime::Notify(kSong, Picked() + ": " + error.what());
                                               return Runtime::Post([] { Runtime::SetEnabled(*songMod, false, false); });
                                           }
                                           Begin(Play::Song);
                                           StartSong();
                                       },
                                       [] { End(Play::Song); }, {kTheremin, kUkulele});
        songMod->remembered = false;
        thereminMod->supported = [] { return Supported(true); };
        ukuleleMod->supported = [] { return Supported(false); };
        songMod->supported = [] { return Supported(true) && Supported(false); };
    }
}
