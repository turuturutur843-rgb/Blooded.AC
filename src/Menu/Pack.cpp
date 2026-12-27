#include "Pack.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

#include <zlib.h>

extern "C" const std::uint8_t bloodedvr_pack[];
extern "C" const std::uint8_t bloodedvr_pack_end[];
extern "C" const std::uint8_t bloodedvr_emotes[];
extern "C" const std::uint8_t bloodedvr_emotes_end[];

namespace BloodedVR::Pack {
    namespace {
        struct Reader {
            const std::uint8_t* at;
            const std::uint8_t* end;

            const std::uint8_t* Take(std::size_t size) {
                if (size > static_cast<std::size_t>(end - at)) throw std::runtime_error("menu pack is damaged");
                const std::uint8_t* start = at;
                at += size;
                return start;
            }

            int Int() {
                int value;
                std::memcpy(&value, Take(4), 4);
                return value;
            }

            float Float() {
                float value;
                std::memcpy(&value, Take(4), 4);
                return value;
            }

            std::size_t Count() {
                const int value = Int();
                if (value < 0 || value > end - at) throw std::runtime_error("menu pack is damaged");
                return static_cast<std::size_t>(value);
            }

            std::string String() {
                const std::size_t size = Count();
                return {reinterpret_cast<const char*>(Take(size)), size};
            }

            template <std::size_t N>
            void Floats(std::array<float, N>& values) {
                std::memcpy(values.data(), Take(N * sizeof(float)), N * sizeof(float));
            }

            template <typename T>
            std::vector<T> Many(std::size_t count) {
                const std::uint8_t* source = Take(count * sizeof(T));
                std::vector<T> values(count);
                if (count) std::memcpy(values.data(), source, count * sizeof(T));
                return values;
            }

            Image Picture() {
                Image image;
                image.width = Int();
                image.height = Int();
                image.pixels = Many<std::uint8_t>(static_cast<std::size_t>(image.width) * image.height * 4);
                return image;
            }
        };


        struct Entry {
            std::string name;
            std::string display;
            const std::uint8_t* data = nullptr;
            uLong packed = 0;
            uLongf size = 0;
        };

        const std::vector<Entry>& Entries() {
            static const std::vector<Entry> entries = [] {
                Reader reader{bloodedvr_pack, bloodedvr_pack_end};
                if (std::memcmp(reader.Take(4), "SLUI", 4) != 0) throw std::runtime_error("menu pack is damaged");
                std::vector<Entry> list(reader.Count());
                std::vector<int> offsets;
                for (Entry& entry : list) {
                    entry.name = reader.String();
                    entry.display = reader.String();
                    offsets.push_back(reader.Int());
                    entry.packed = static_cast<uLong>(reader.Int());
                    entry.size = static_cast<uLongf>(reader.Int());
                }
                for (std::size_t i = 0; i < list.size(); ++i) list[i].data = reader.at + offsets[i];
                return list;
            }();
            return entries;
        }

        std::vector<std::uint8_t> Unpack(const std::string& name) {
            for (const Entry& entry : Entries()) {
                if (entry.name != name) continue;
                std::vector<std::uint8_t> data(entry.size);
                uLongf size = entry.size;
                if (uncompress(data.data(), &size, entry.data, entry.packed) != Z_OK || size != entry.size) {
                    throw std::runtime_error("menu pack is damaged");
                }
                return data;
            }
            throw std::runtime_error("the menu pack is missing a part");
        }
    }

    float ToLinear(float value) { return value <= 0.04045f ? value / 12.92f : std::pow((value + 0.055f) / 1.055f, 2.4f); }
    float ToGamma(float value) { return value <= 0.0031308f ? value * 12.92f : 1.055f * std::pow(value, 1.0f / 2.4f) - 0.055f; }

    const Font& LoadFont() {
        static const Font font = [] {
            const std::vector<std::uint8_t> data = Unpack("font");
            Reader reader{data.data(), data.data() + data.size()};
            Font loaded;
            loaded.atlas.width = reader.Int();
            loaded.atlas.height = reader.Int();
            loaded.size = reader.Float();
            loaded.ascent = reader.Float();
            loaded.descent = reader.Float();
            loaded.line = reader.Float();
            const std::size_t count = reader.Count();
            for (std::size_t i = 0; i < count; ++i) {
                Glyph& glyph = loaded.glyphs[reader.Int()];
                glyph.advance = reader.Float();
                reader.Floats(glyph.box);
                reader.Floats(glyph.uv);
            }
            const std::size_t pixels = static_cast<std::size_t>(loaded.atlas.width) * loaded.atlas.height;
            const std::uint8_t* cover = reader.Take(pixels);
            loaded.atlas.pixels.assign(pixels * 4, 255);
            for (std::size_t i = 0; i < pixels; ++i) loaded.atlas.pixels[i * 4 + 3] = cover[i];
            loaded.white = {8.0f / static_cast<float>(loaded.atlas.width), 8.0f / static_cast<float>(loaded.atlas.height)};
            return loaded;
        }();
        return font;
    }

    std::vector<Clip> LoadClips(const std::string& entry) {
        const std::vector<std::uint8_t> data = Unpack(entry);
        Reader reader{data.data(), data.data() + data.size()};
        std::vector<Clip> clips(reader.Count());
        for (Clip& clip : clips) {
            clip.name = reader.String();
            clip.samples = reader.Many<std::int16_t>(reader.Count());
            while ((reader.at - data.data()) % 4 != 0) reader.Take(1);
        }
        return clips;
    }

    EmoteBook LoadEmotes() {
        Reader packed{bloodedvr_emotes, bloodedvr_emotes_end};
        if (std::memcmp(packed.Take(4), "SLEM", 4) != 0) throw std::runtime_error("emote pack is damaged");
        std::vector<std::uint8_t> data(static_cast<std::size_t>(packed.Int()));
        uLongf size = static_cast<uLongf>(data.size());
        if (uncompress(data.data(), &size, packed.at, static_cast<uLong>(packed.end - packed.at)) != Z_OK || size != data.size()) {
            throw std::runtime_error("emote pack is damaged");
        }
        Reader reader{data.data(), data.data() + data.size()};
        EmoteBook book;
        book.pages.resize(reader.Count());
        book.motions.resize(reader.Count());
        for (EmotePage& page : book.pages) {
            page.title = reader.String();
            page.emotes.resize(reader.Count());
            for (EmoteEntry& emote : page.emotes) {
                emote.name = reader.String();
                emote.motion = reader.Int();
                if (emote.motion < 0 || emote.motion >= static_cast<int>(book.motions.size())) throw std::runtime_error("emote pack is damaged");
            }
        }
        for (Motion& motion : book.motions) {
            motion.frames = reader.Int();
            motion.loop = reader.Int() != 0;
            motion.rate = reader.Float();
            if (motion.frames < 2) throw std::runtime_error("emote pack is damaged");
            const std::size_t count = static_cast<std::size_t>(motion.frames) * Motion::kValues;
            const std::uint8_t* low = reader.Take(count * 2);
            const std::uint8_t* high = low + count;
            motion.samples.resize(count);
            for (int value = 0; value < Motion::kValues; ++value) {
                std::uint16_t sum = 0;
                for (int frame = 0; frame < motion.frames; ++frame) {
                    const std::size_t source = static_cast<std::size_t>(value) * motion.frames + frame;
                    sum = static_cast<std::uint16_t>(sum + (low[source] | high[source] << 8));
                    motion.samples[static_cast<std::size_t>(frame) * Motion::kValues + value] = static_cast<std::int16_t>(sum);
                }
            }
        }
        return book;
    }
}
