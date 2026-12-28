#include "Song.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string_view>

namespace BloodedVR::Song {
    namespace {
        constexpr std::size_t kMostNotes = 30000;
        constexpr double kLongest = 1200.0;

        struct Sheet {
            const char* name;
            double tempo;
            double strum;
            const char* melody;
            const char* chords;
        };

        constexpr Sheet kSheets[] = {
                {"Twinkle Twinkle", 120, 1,
                 "C5 C5 G5 G5 | A5 A5 G5:2 | F5 F5 E5 E5 | D5 D5 C5:2 | G5 G5 F5 F5 | E5 E5 D5:2 | G5 G5 F5 F5 | E5 E5 D5:2 | "
                 "C5 C5 G5 G5 | A5 A5 G5:2 | F5 F5 E5 E5 | D5 D5 C5:2",
                 "C:4 | F:2 C:2 | F:2 C:2 | G:2 C:2 | C:2 F:2 | C:2 G:2 | C:2 F:2 | C:2 G:2 | C:4 | F:2 C:2 | F:2 C:2 | G:2 C:2"},
                {"Ode To Joy", 130, 1,
                 "E5 E5 F5 G5 | G5 F5 E5 D5 | C5 C5 D5 E5 | E5:1.5 D5:0.5 D5:2 | E5 E5 F5 G5 | G5 F5 E5 D5 | C5 C5 D5 E5 | D5:1.5 C5:0.5 C5:2 | "
                 "D5 D5 E5 C5 | D5 E5:0.5 F5:0.5 E5 C5 | D5 E5:0.5 F5:0.5 E5 D5 | C5 D5 G4:2 | "
                 "E5 E5 F5 G5 | G5 F5 E5 D5 | C5 C5 D5 E5 | D5:1.5 C5:0.5 C5:2",
                 "C:4 | G:4 | C:4 | C:2 G:2 | C:4 | G:4 | C:4 | G:2 C:2 | G:2 C:2 | G:2 C:2 | G:2 C:2 | Am D G:2 | C:4 | G:4 | C:4 | G:2 C:2"},
                {"Happy Birthday", 120, 1,
                 "-:2 G4:0.75 G4:0.25 | A4 G4 C5 | B4:2 G4:0.75 G4:0.25 | A4 G4 D5 | C5:2 G4:0.75 G4:0.25 | G5 E5 C5 | B4 A4 F5:0.75 F5:0.25 | E5 C5 D5 | C5:3",
                 "-:3 | C:3 | G:3 | G:3 | C:3 | C:3 | F:3 | C:2 G | C:3"},
                {"Jingle Bells", 190, 2,
                 "E5 E5 E5:2 | E5 E5 E5:2 | E5 G5 C5:1.5 D5:0.5 | E5:4 | F5 F5 F5:1.5 F5:0.5 | F5 E5 E5 E5:0.5 E5:0.5 | E5 D5 D5 E5 | D5:2 G5:2 | "
                 "E5 E5 E5:2 | E5 E5 E5:2 | E5 G5 C5:1.5 D5:0.5 | E5:4 | F5 F5 F5:1.5 F5:0.5 | F5 E5 E5 E5:0.5 E5:0.5 | G5 G5 F5 D5 | C5:4",
                 "C:4 | C:4 | C:4 | C:4 | F:4 | C:4 | D:4 | G:4 | C:4 | C:4 | C:4 | C:4 | F:4 | C:4 | G:4 | C:4"},
                {"Korobeiniki", 144, 1,
                 "E5 B4:0.5 C5:0.5 D5 C5:0.5 B4:0.5 | A4 A4:0.5 C5:0.5 E5 D5:0.5 C5:0.5 | B4:1.5 C5:0.5 D5 E5 | C5 A4 A4:2 | "
                 "-:0.5 D5 F5:0.5 A5 G5:0.5 F5:0.5 | E5:1.5 C5:0.5 E5 D5:0.5 C5:0.5 | B4 B4:0.5 C5:0.5 D5 E5 | C5 A4 A4:2 | "
                 "E5:2 C5:2 | D5:2 B4:2 | C5:2 A4:2 | G#4:2 B4:2 | E5:2 C5:2 | D5:2 B4:2 | C5 E5 A5:2 | G#5:4 | "
                 "E5 B4:0.5 C5:0.5 D5 C5:0.5 B4:0.5 | A4 A4:0.5 C5:0.5 E5 D5:0.5 C5:0.5 | B4:1.5 C5:0.5 D5 E5 | C5 A4 A4:2",
                 "E:4 | Am:4 | E:4 | Am:4 | Dm:4 | C:4 | E:4 | Am:4 | Am:4 | E:4 | Am:4 | E:4 | Am:4 | E:4 | Am:4 | E:4 | E:4 | Am:4 | E:4 | Am:4"},
                {"Fur Elise", 140, 0,
                 "-:2 E5:0.5 D#5:0.5 | E5:0.5 D#5:0.5 E5:0.5 B4:0.5 D5:0.5 C5:0.5 | A4 -:0.5 C4:0.5 E4:0.5 A4:0.5 | B4 -:0.5 E4:0.5 G#4:0.5 B4:0.5 | "
                 "C5 -:0.5 E4:0.5 E5:0.5 D#5:0.5 | E5:0.5 D#5:0.5 E5:0.5 B4:0.5 D5:0.5 C5:0.5 | A4 -:0.5 C4:0.5 E4:0.5 A4:0.5 | B4 -:0.5 E4:0.5 C5:0.5 B4:0.5 | "
                 "A4 -:0.5 B4:0.5 C5:0.5 D5:0.5 | E5:1.5 G4:0.5 F5:0.5 E5:0.5 | D5:1.5 F4:0.5 E5:0.5 D5:0.5 | C5:1.5 E4:0.5 D5:0.5 C5:0.5 | "
                 "B4 -:0.5 E4:0.5 E5:0.5 E4:0.5 | E5:0.5 E4:0.5 E5:0.5 D#5:0.5 E5:0.5 D#5:0.5 | E5:0.5 D#5:0.5 E5:0.5 B4:0.5 D5:0.5 C5:0.5 | "
                 "A4 -:0.5 C4:0.5 E4:0.5 A4:0.5 | B4 -:0.5 E4:0.5 G#4:0.5 B4:0.5 | C5 -:0.5 E4:0.5 E5:0.5 D#5:0.5 | "
                 "E5:0.5 D#5:0.5 E5:0.5 B4:0.5 D5:0.5 C5:0.5 | A4 -:0.5 C4:0.5 E4:0.5 A4:0.5 | B4 -:0.5 E4:0.5 C5:0.5 B4:0.5 | A4:3",
                 "-:3 | -:3 | Am:3 | E:3 | Am:3 | -:3 | Am:3 | E:3 | Am:3 | C:3 | G:3 | Am:3 | E:3 | -:3 | -:3 | Am:3 | E:3 | Am:3 | -:3 | Am:3 | E:3 | Am:3"},
                {"Canon In D", 100, 1,
                 "F#5:2 E5:2 | D5:2 C#5:2 | B4:2 A4:2 | B4:2 C#5:2 | D5:2 C#5:2 | B4:2 A4:2 | G4:2 F#4:2 | G4:2 E4:2 | "
                 "D5 F#5 A5 G5 | F#5 D5 F#5 E5 | D5 B4 D5 A5 | G5 B5 A5 G5 | D5:4",
                 "D:2 A:2 | Bm:2 F#m:2 | G:2 D:2 | G:2 A:2 | D:2 A:2 | Bm:2 F#m:2 | G:2 D:2 | G:2 A:2 | D:2 A:2 | Bm:2 F#m:2 | G:2 D:2 | G:2 A:2 | D:4"},
                {"Amazing Grace", 90, 1,
                 "-:2 D4 | G4:2 B4:0.5 G4:0.5 | B4:2 A4 | G4:2 E4 | D4:2 D4 | G4:2 B4:0.5 G4:0.5 | B4:2 A4 | D5:3 | D5:2 B4 | "
                 "D5:2 B4:0.5 G4:0.5 | D4:2 E4 | G4:2 G4:0.5 E4:0.5 | D4:2 D4 | G4:2 B4:0.5 G4:0.5 | B4:2 A4 | G4:3",
                 "-:3 | G:3 | G:3 | C:3 | G:3 | G:3 | G:3 | D:3 | D:3 | G:3 | G:3 | C:3 | G:3 | G:3 | D:3 | G:3"},
                {"Greensleeves", 130, 1,
                 "-:2 A4 | C5:2 D5 | E5:1.5 F5:0.5 E5 | D5:2 B4 | G4:1.5 A4:0.5 B4 | C5:2 A4 | A4:1.5 G#4:0.5 A4 | B4:2 G#4 | E4:2 A4 | "
                 "C5:2 D5 | E5:1.5 F5:0.5 E5 | D5:2 B4 | G4:1.5 A4:0.5 B4 | C5:1.5 B4:0.5 A4 | G#4:1.5 F#4:0.5 G#4 | A4:3 | A4:3 | "
                 "G5:3 | G5:1.5 F#5:0.5 E5 | D5:2 B4 | G4:1.5 A4:0.5 B4 | C5:2 A4 | A4:1.5 G#4:0.5 A4 | B4:2 G#4 | E4:3 | "
                 "G5:3 | G5:1.5 F#5:0.5 E5 | D5:2 B4 | G4:1.5 A4:0.5 B4 | C5:1.5 B4:0.5 A4 | G#4:1.5 F#4:0.5 G#4 | A4:3 | A4:3",
                 "-:3 | Am:3 | Am:3 | G:3 | G:3 | Am:3 | Am:3 | E:3 | E:3 | Am:3 | Am:3 | G:3 | G:3 | Am:3 | E:3 | Am:3 | Am:3 | "
                 "C:3 | C:3 | G:3 | G:3 | Am:3 | Am:3 | E:3 | E:3 | C:3 | C:3 | G:3 | G:3 | Am:3 | E:3 | Am:3 | Am:3"},
                {"Mountain King", 150, 1,
                 "A3:0.5 B3:0.5 C4:0.5 D4:0.5 E4:0.5 C4:0.5 E4 | D#4:0.5 B3:0.5 D#4 D4:0.5 A#3:0.5 D4 | A3:0.5 B3:0.5 C4:0.5 D4:0.5 E4:0.5 C4:0.5 E4:0.5 A4:0.5 | G4:0.5 E4:0.5 C4:0.5 E4:0.5 G4:2 | "
                 "A3:0.5 B3:0.5 C4:0.5 D4:0.5 E4:0.5 C4:0.5 E4 | D#4:0.5 B3:0.5 D#4 D4:0.5 A#3:0.5 D4 | A3:0.5 B3:0.5 C4:0.5 D4:0.5 E4:0.5 C4:0.5 E4:0.5 A4:0.5 | G4:0.5 E4:0.5 C4:0.5 E4:0.5 G4:2 | "
                 "A4:0.5 B4:0.5 C5:0.5 D5:0.5 E5:0.5 C5:0.5 E5 | D#5:0.5 B4:0.5 D#5 D5:0.5 A#4:0.5 D5 | A4:0.5 B4:0.5 C5:0.5 D5:0.5 E5:0.5 C5:0.5 E5:0.5 A5:0.5 | G5:0.5 E5:0.5 C5:0.5 E5:0.5 G5:2 | "
                 "A4:0.5 B4:0.5 C5:0.5 D5:0.5 E5:0.5 C5:0.5 E5 | D#5:0.5 B4:0.5 D#5 D5:0.5 A#4:0.5 D5 | A4:0.5 B4:0.5 C5:0.5 D5:0.5 E5:0.5 C5:0.5 E5:0.5 A5:0.5 | G5:0.5 E5:0.5 C5:0.5 E5:0.5 G5:2 | A5:4",
                 "Am:4 | B:2 A#:2 | Am:4 | C:4 | Am:4 | B:2 A#:2 | Am:4 | C:4 | Am:4 | B:2 A#:2 | Am:4 | C:4 | Am:4 | B:2 A#:2 | Am:4 | C:4 | Am:4"},
        };

        constexpr const char* kNames[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

        int Letter(char letter) {
            constexpr int steps[] = {9, 11, 0, 2, 4, 5, 7};
            if (letter < 'A' || letter > 'G') throw std::runtime_error("a note is broken");
            return steps[letter - 'A'];
        }

        struct Token {
            std::string text;
            double beats = 1.0;
        };

        std::vector<Token> Split(const char* text) {
            std::vector<Token> tokens;
            std::istringstream stream(text);
            for (std::string word; stream >> word;) {
                if (word == "|") continue;
                const std::size_t mark = word.find(':');
                tokens.push_back({word.substr(0, mark), mark == std::string::npos ? 1.0 : std::strtod(word.c_str() + mark + 1, nullptr)});
            }
            return tokens;
        }

        void AddMelody(Score& score, const Sheet& sheet) {
            const double beat = 60.0 / sheet.tempo;
            double at = 0.0;
            for (const Token& token : Split(sheet.melody)) {
                if (token.text != "-") {
                    const int sharp = token.text[1] == '#' ? 1 : 0;
                    const int pitch = Letter(token.text[0]) + sharp + 12 * (token.text[1 + sharp] - '0' + 1);
                    score.notes.push_back({at * beat, token.beats * beat, pitch, 1.0f, true});
                }
                at += token.beats;
            }
            score.length = at * beat;
        }

        void AddChords(Score& score, const Sheet& sheet) {
            const double beat = 60.0 / sheet.tempo;
            double at = 0.0;
            for (const Token& token : Split(sheet.chords)) {
                if (token.text != "-") {
                    const bool sharp = token.text.size() > 1 && token.text[1] == '#';
                    const int root = 48 + (Letter(token.text[0]) + sharp) % 12;
                    const int third = root + (token.text.back() == 'm' ? 3 : 4);
                    const auto add = [&](double when, int pitch, float volume) {
                        score.notes.push_back({(at + when) * beat, (token.beats - when) * beat, pitch, volume, false});
                    };
                    add(0.0, root, 0.75f);
                    add(0.0, third, 0.6f);
                    add(0.0, root + 7, 0.6f);
                    for (double when = sheet.strum; sheet.strum > 0.0 && when < token.beats; when += sheet.strum) {
                        add(when, third, 0.4f);
                        add(when, root + 7, 0.4f);
                    }
                }
                at += token.beats;
            }
        }

        struct Bytes {
            const std::uint8_t* at;
            const std::uint8_t* end;

            std::size_t Left() const { return static_cast<std::size_t>(end - at); }

            std::uint32_t Number(int bytes) {
                if (Left() < static_cast<std::size_t>(bytes)) throw std::runtime_error("the file is cut off");
                std::uint32_t value = 0;
                while (bytes-- > 0) value = value << 8 | *at++;
                return value;
            }

            std::uint32_t Length() {
                std::uint32_t value = 0;
                for (int i = 0; i < 4; ++i) {
                    const std::uint32_t part = Number(1);
                    value = value << 7 | (part & 0x7F);
                    if (!(part & 0x80)) return value;
                }
                throw std::runtime_error("the file is broken");
            }

            Bytes Take(std::uint32_t size) {
                if (Left() < size) throw std::runtime_error("the file is cut off");
                const Bytes part{at, at + size};
                at += size;
                return part;
            }
        };

        struct Event {
            std::uint64_t tick;
            bool tempo;
            int channel;
            int pitch;
            std::uint32_t value;
        };

        void ReadTrack(Bytes track, std::vector<Event>& events) {
            constexpr std::uint32_t kDrums = 9;
            std::uint64_t tick = 0;
            std::uint32_t status = 0;
            while (track.Left() > 0) {
                tick += track.Length();
                std::uint32_t first = track.Number(1);
                if (first == 0xFF) {
                    const std::uint32_t kind = track.Number(1);
                    Bytes body = track.Take(track.Length());
                    if (kind == 0x2F) return;
                    if (kind == 0x51 && body.Left() == 3) events.push_back({tick, true, 0, 0, body.Number(3)});
                    continue;
                }
                if (first == 0xF0 || first == 0xF7) {
                    track.Take(track.Length());
                    continue;
                }
                if (first >= 0xF0) throw std::runtime_error("the file is broken");
                if (first & 0x80) {
                    status = first;
                    first = track.Number(1);
                } else if (!status) {
                    throw std::runtime_error("the file is broken");
                }
                const std::uint32_t kind = status >> 4;
                const std::uint32_t second = kind == 0xC || kind == 0xD ? 0 : track.Number(1);
                const std::uint32_t channel = status & 0xF;
                if ((kind != 0x8 && kind != 0x9) || channel == kDrums) continue;
                if (events.size() > kMostNotes * 2) throw std::runtime_error("the song has too many notes");
                events.push_back({tick, false, static_cast<int>(channel), static_cast<int>(first & 0x7F), kind == 0x9 ? second & 0x7F : 0});
            }
        }

        void MarkLead(std::vector<Note>& notes) {
            constexpr double kTogether = 0.02;
            constexpr double kForgotten = 1.0;
            double until = -10.0;
            int pitch = 0;
            for (std::size_t i = 0; i < notes.size();) {
                std::size_t next = i;
                std::size_t top = i;
                for (; next < notes.size() && notes[next].start - notes[i].start < kTogether; ++next) {
                    if (notes[next].pitch > notes[top].pitch) top = next;
                }
                Note& note = notes[top];
                const bool open = note.start >= until - 0.03;
                if (note.pitch >= pitch || (open && note.pitch >= pitch - 12) || note.start > until + kForgotten) {
                    note.lead = true;
                    until = note.start + note.length;
                    pitch = note.pitch;
                }
                i = next;
            }
        }
    }

    std::vector<std::string> BuiltIn() {
        std::vector<std::string> names;
        for (const Sheet& sheet : kSheets) names.emplace_back(sheet.name);
        return names;
    }

    Score Compose(const std::string& name) {
        const auto sheet = std::find_if(std::begin(kSheets), std::end(kSheets), [&](const Sheet& one) { return name == one.name; });
        if (sheet == std::end(kSheets)) throw std::runtime_error("that song is gone");
        Score score;
        AddMelody(score, *sheet);
        AddChords(score, *sheet);
        std::stable_sort(score.notes.begin(), score.notes.end(), [](const Note& left, const Note& right) { return left.start < right.start; });
        return score;
    }

    Score ReadMidi(const std::vector<std::uint8_t>& data) {
        Bytes file{data.data(), data.data() + data.size()};
        if (file.Number(4) != 0x4D546864) throw std::runtime_error("it is not a MIDI file");
        Bytes header = file.Take(file.Number(4));
        const std::uint32_t format = header.Number(2);
        header.Number(2);
        const std::uint32_t division = header.Number(2);
        if (format > 1) throw std::runtime_error("this kind of MIDI file is not supported");
        std::vector<Event> events;
        while (file.Left() >= 8) {
            const std::uint32_t kind = file.Number(4);
            const std::uint32_t size = file.Number(4);
            const Bytes body = file.Take(static_cast<std::uint32_t>(std::min<std::size_t>(size, file.Left())));
            if (kind == 0x4D54726B) ReadTrack(body, events);
        }
        const auto order = [](const Event& event) { return event.tempo ? 0 : event.value == 0 ? 1 : 2; };
        std::stable_sort(events.begin(), events.end(), [&](const Event& left, const Event& right) {
            return left.tick != right.tick ? left.tick < right.tick : order(left) < order(right);
        });

        const bool frames = division & 0x8000;
        const double perSecond = frames ? static_cast<double>(256 - (division >> 8 & 0xFF)) * (division & 0xFF) : 0.0;
        if (!frames && division == 0) throw std::runtime_error("the file is broken");
        double secondsPerTick = frames ? 1.0 / std::max(perSecond, 1.0) : 0.5 / division;
        double now = 0.0;
        std::uint64_t tick = 0;
        std::map<std::pair<int, int>, std::vector<std::size_t>> held;
        Score score;
        for (const Event& event : events) {
            now += static_cast<double>(event.tick - tick) * secondsPerTick;
            tick = event.tick;
            if (now > kLongest) break;
            if (event.tempo) {
                if (!frames && event.value > 0) secondsPerTick = event.value / 1000000.0 / division;
                continue;
            }
            auto& same = held[{event.channel, event.pitch}];
            if (event.value > 0) {
                same.push_back(score.notes.size());
                score.notes.push_back({now, -1.0, event.pitch, static_cast<float>(event.value) / 127.0f, false});
            } else if (!same.empty()) {
                Note& note = score.notes[same.front()];
                note.length = now - note.start;
                same.erase(same.begin());
            }
        }
        if (score.notes.empty()) throw std::runtime_error("there are no notes in it");
        const double first = score.notes.front().start;
        for (Note& note : score.notes) {
            if (note.length < 0.0) note.length = std::min(now - note.start, 4.0);
            note.length = std::max(note.length, 0.05);
            note.start -= first;
            score.length = std::max(score.length, note.start + note.length);
        }
        MarkLead(score.notes);
        return score;
    }

    std::vector<Note> LeadLine(const Score& score) {
        constexpr double kBreath = 0.07;
        std::vector<Note> line;
        for (const Note& note : score.notes) if (note.lead) line.push_back(note);
        for (std::size_t i = 0; i + 1 < line.size(); ++i) {
            const double room = line[i + 1].start - line[i].start;
            const double most = line[i + 1].pitch == line[i].pitch ? room - std::min(kBreath, room * 0.4) : room;
            line[i].length = std::min(line[i].length, most);
        }
        return line;
    }

    void Thin(std::vector<Note>& chord, std::size_t most) {
        std::stable_sort(chord.begin(), chord.end(), [](const Note& left, const Note& right) {
            return left.lead != right.lead ? left.lead : left.pitch < right.pitch;
        });
        if (chord.size() > most) chord.erase(chord.begin() + static_cast<std::ptrdiff_t>(most / 2), chord.end() - static_cast<std::ptrdiff_t>(most - most / 2));
    }

    std::vector<int> Ladder(int scale, int key, int octaves) {
        static const std::vector<int> scales[] = {{0, 2, 4, 7, 9}, {0, 2, 4, 5, 7, 9, 11}, {0, 2, 3, 5, 7, 8, 10}, {0, 3, 5, 6, 7, 10}, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}};
        const std::vector<int>& steps = scales[std::clamp(scale, 0, 4)];
        const int low = (octaves > 1 ? 48 : 60) + key;
        std::vector<int> ladder;
        for (int octave = 0; octave < octaves; ++octave) for (const int step : steps) ladder.push_back(low + octave * 12 + step);
        ladder.push_back(low + octaves * 12);
        return ladder;
    }

    std::vector<int> Chord(int root, int scale, int key) {
        constexpr std::array<int, 7> major{0, 2, 4, 5, 7, 9, 11};
        constexpr std::array<int, 7> minor{0, 2, 3, 5, 7, 8, 10};
        const std::array<int, 7>& steps = scale == 2 || scale == 3 ? minor : major;
        const auto fits = [&](int up) { return std::find(steps.begin(), steps.end(), ((root - key + up) % 12 + 12) % 12) != steps.end(); };
        const bool known = fits(0);
        return {root, root + (known && !fits(4) ? 3 : 4), root + (known && !fits(7) ? 6 : 7), root + 12};
    }

    int Fold(int pitch, int low, int high) {
        while (pitch < low) pitch += 12;
        while (pitch > high) pitch -= 12;
        return pitch;
    }

    float Frequency(int pitch) { return 440.0f * std::exp2(static_cast<float>(pitch - 69) / 12.0f); }

    std::string Name(int pitch) { return kNames[pitch % 12] + std::to_string(pitch / 12 - 1); }
}
