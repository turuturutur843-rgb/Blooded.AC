#include "BotBrain.hpp"
#include "Data.hpp"
#include "SpokenNames.hpp"

#include <algorithm>
#include <charconv>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <optional>
#include <set>
#include <sstream>

namespace BloodedVR::BotBrain {
    namespace {
        using List = std::vector<std::string>;

        constexpr const char* kNumbers[] = {"zero", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine", "ten",
                                            "eleven", "twelve", "thirteen", "fourteen", "fifteen", "sixteen", "seventeen", "eighteen", "nineteen", "twenty"};

        const std::map<std::string, int, std::less<>> kColours = {{"red", 0}, {"orange", 20}, {"yellow", 42}, {"green", 85}, {"cyan", 128}, {"blue", 165}, {"purple", 195}, {"pink", 225}};
        const std::map<std::string, float, std::less<>> kSizes = {{"tiny", -0.8f}, {"small", -0.4f}, {"little", -0.4f}, {"big", 0.4f}, {"large", 0.4f}, {"huge", 0.7f}, {"giant", 1.0f}};
        const std::map<std::string, float, std::less<>> kSteps = {{"bigger", 0.4f}, {"larger", 0.4f}, {"smaller", -0.4f}, {"tinier", -0.4f}};
        const std::map<std::string, int, std::less<>> kTens = {{"thirty", 30}, {"forty", 40}, {"fifty", 50}, {"sixty", 60}, {"seventy", 70}, {"eighty", 80}, {"ninety", 90}};
        const std::map<std::string, const char*, std::less<>> kSame = {{"golden", "gold"}, {"gigantic", "giant"}, {"massive", "giant"}, {"enormous", "huge"}, {"violet", "purple"},
                                                                       {"magenta", "pink"}, {"lime", "green"}, {"dont", "don't"},
                                                                       {"max", "maximum"}, {"maxximum", "maximum"}, {"maximun", "maximum"}, {"maximumm", "maximum"},
                                                                       {"maxmimum", "maximum"}, {"maximium", "maximum"}, {"maxium", "maximum"}, {"maxed", "maximum"}, {"maxxed", "maximum"},
                                                                       {"maximize", "maximum"}, {"maximise", "maximum"}};
        constexpr int kGoldHue = 35;
        constexpr float kNear = 0.8f;

        const std::map<std::string, const char*, std::less<>> kNicknames = {
            {"sniper", "item_arena_sniper"}, {"arena sniper", "item_arena_sniper"},
            {"sniper rifle", "item_precision_rifle"}, {"precision rifle", "item_precision_rifle"}, {"rifle", "item_precision_rifle"},
            {"mini gun", "item_gatling_gun"}, {"machine gun", "item_gatling_gun"}, {"rocket launcher", "item_rpg"}, {"bazooka", "item_rpg"},
            {"r p g", "item_rpg"}, {"grapple", "item_grappling_hook"}, {"grapple hook", "item_grappling_hook"}, {"light saber", "item_energy_sword_red"},
            {"laser sword", "item_energy_sword_red"}, {"gun", "item_revolver"}, {"bomb", "item_timebomb"},
            {"pistol", "item_arena_pistol"}, {"money", "item_goldbar"}, {"gold", "item_goldbar"},
            {"camera", "item_disposable_camera"}, {"hammer", "item_dwarven_hammer"}, {"bat", "item_baseball_bat"}, {"ball", "item_soccer_ball"},
            {"shotgun", "item_shotgun"}, {"arena shotgun", "item_arena_shotgun"},
            {"company ration", "item_company_ration"}, {"healing company ration", "item_company_ration_heal"},
            {"floppy disc", "item_floppy3"}, {"floppy three", "item_floppy3"}, {"floppy five", "item_floppy5"},
            {"cola", "item_cola"}, {"omega blade", "item_energy_sword_dual"}, {"omega dagger", "item_omega_blade"},
            {"pizza dough", "item_pizza"}, {"dough", "item_pizza_dough"},
            {"vhs core", "item_quest_vhs_vhs-core"}, {"double v h s core", "item_quest_vhs_vhs_core"}, {"double vhs core", "item_quest_vhs_vhs_core"},
            {"new years ball", "item_new_year_ball"}, {"new year ball", "item_new_year_ball"},
            {"new years", "item_new_year_ball"}, {"new year", "item_new_year_ball"},
            {"christmas ball", "item_metal_ball_xmas"}, {"peppermint ball", "item_metal_ball_xmas"}, {"pet", "item_pet"},
            {"xmas ball", "item_metal_ball_xmas"}, {"metal christmas ball", "item_metal_ball_xmas"},
            {"gta six", "item_gorillathiccaura"}, {"grand theft auto six", "item_gorillathiccaura"},
            {"dice", "item_d20"}, {"card", "item_rare_card"}, {"pokemon card", "item_rare_card"}, {"keycard", "item_keycard"}, {"egg", "item_egg"}, {"soda", "item_ac_cola"},
            {"coke", "item_cola"}, {"safe zone", "item_portable_safe_zone"}, {"guitar", "item_ukulele"}, {"nuke", "item_c4_explosive"},
            {"sticky bomb", "item_sticky_dynamite"}, {"flash", "item_flashbang"}, {"duck", "item_rubberducky"}, {"backpack", "item_backpack"},
            {"fishing rod", "item_basic_fishing_rod"}, {"water gun", "item_water_gun_blue"}, {"shield", "item_shield"}, {"balloon", "item_balloon"},
        };

        const std::map<std::string, List, std::less<>> kKinds = {
            {"food", {"item_banana", "item_apple", "item_pizza", "item_burrito", "item_carrot", "item_orange", "item_pineapple", "item_tomato", "item_popcorn", "item_turkey_leg", "item_pumpkin_pie"}},
            {"drink", {"item_ac_cola", "item_cola_large", "item_hot_cocoa", "item_prune_juice"}},
            {"weapon", {"item_crossbow", "item_great_sword", "item_revolver", "item_shotgun", "item_viking_hammer", "item_baseball_bat"}},
            {"sword", {"item_great_sword", "item_stellarsword_blue", "item_energy_sword_green", "item_demon_sword", "item_katana_big"}},
            {"fish", {"item_fish_gold_fish", "item_fish_salmon", "item_fish_tuna", "item_fish_pufferfish", "item_fish_rainbow_trout", "item_fish_seahorse"}},
            {"toy", {"item_trampoline", "item_pogostick", "item_whoopie", "item_boombox", "item_rubberducky", "item_football", "item_finger_board"}},
            {"flying", {"item_jetpack", "item_hoverpad", "item_hoverboard"}},
            {"treasure", {"item_goldbar", "item_goldcoin", "item_ruby", "item_trophy"}},
            {"light", {"item_flashlight", "item_glowstick", "item_lantern_cny"}},
            {"music", {"item_boombox", "item_ukulele", "item_theremin", "item_vuvuzela", "item_hawaiian_drum"}},
            {"explosive", {"item_grenade", "item_dynamite", "item_c4_explosive", "item_timebomb"}},
        };
        const std::map<std::string, const char*, std::less<>> kKindWords = {
            {"food", "food"}, {"snack", "food"}, {"eat", "food"}, {"hungry", "food"}, {"lunch", "food"}, {"dinner", "food"}, {"breakfast", "food"},
            {"drink", "drink"}, {"thirsty", "drink"}, {"weapon", "weapon"}, {"fight", "weapon"}, {"sword", "sword"}, {"fish", "fish"},
            {"toy", "toy"}, {"play", "toy"}, {"fun", "toy"}, {"bored", "toy"}, {"fly", "flying"}, {"flying", "flying"},
            {"treasure", "treasure"}, {"rich", "treasure"}, {"dark", "light"}, {"music", "music"}, {"explosive", "explosive"}, {"explode", "explosive"},
        };

        const std::set<std::string, std::less<>> kSpawnWords = {"spawn", "spawned", "spawning", "give", "get", "make", "summon", "want", "need", "drop", "bring", "hand"};
        const std::set<std::string, std::less<>> kChatVerbs = {"spawn", "summon", "give", "make", "tp", "teleport"};
        const std::set<std::string, std::less<>> kGiveWords = {"give", "get", "bring", "hand"};
        const std::set<std::string, std::less<>> kRandomWords = {"random", "something", "anything", "surprise", "stuff", "any", "whatever"};
        const std::set<std::string, std::less<>> kAgainWords = {"another", "again", "more", "same", "usual", "extra"};
        const std::set<std::string, std::less<>> kPointWords = {"it", "that", "them", "this", "one", "ones", "instead", "but", "in", "thing", "now", "it's"};
        const std::set<std::string, std::less<>> kCleanWords = {"delete", "remove", "clean", "undo", "erase", "rid"};
        const std::map<std::string, List, std::less<>> kSpokenMods = {
            {"Noclip", {"no clip"}}, {"Frozone", {"fro zone", "frozen zone"}}, {"Show Waypoints", {"show way points", "way points"}}, {"Breadcrumb Trail", {"bread crumb trail", "bread crumbs"}},
            {"No Gun Cooldown", {"no gun cool down"}}, {"No Shotgun Cooldown", {"no shotgun cool down"}}, {"Il2Cpp Dump", {"game dump"}}, {"RPC Blocker", {"r p c blocker", "rpc blocker", "blocker"}},
            {"Unstuck", {"unstuck", "un stuck"}}, {"Joystick Fly", {"joystick fly", "fly", "flying"}}, {"Ghost Monkey", {"ghost monkey", "ghost"}}, {"Invisible", {"invisible", "invisibility"}},
            {"Player Boxes", {"player boxes", "boxes"}}, {"Player Tracers", {"player tracers", "tracers"}}, {"Player Names", {"player names", "names"}}, {"Infinite Ammo", {"infinite ammo", "unlimited ammo"}},
            {"Every Item = Integer Limit", {"every item integer limit", "every item max sell value", "max sell value every item", "maximum sell value for every item",
                                             "max value for every item", "integer limit for every item", "max sell price every item"}},
            {"Every Item = Custom Value", {"every item custom value", "custom sell value every item", "custom value every item",
                                           "every item custom sell value", "custom sell amount for every item", "set every item custom value"}},
        };
        const std::map<std::string, int, std::less<>> kSwitchWords = {{"enable", kTurnOn}, {"enabled", kTurnOn}, {"activate", kTurnOn}, {"disable", kTurnOff}, {"disabled", kTurnOff}, {"deactivate", kTurnOff}, {"toggle", kFlip}};
        const std::map<std::string, int, std::less<>> kPressWords = {{"press", kFlip}, {"click", kFlip}, {"use", kTurnOn}, {"start", kTurnOn}, {"stop", kTurnOff}};
        const std::set<std::string, std::less<>> kTurnWords = {"turn", "turned", "switch"};
        const std::set<std::string, std::less<>> kModFiller = {"a", "the", "please", "my", "me", "for", "and", "now", "mod", "mods", "mode", "button", "to", "can", "you", "could", "would", "will", "just", "hey", "okay"};

        const std::set<std::string, std::less<>> kYesWords = {"yes", "yeah", "yep", "yup", "sure"};
        const std::set<std::string, std::less<>> kNoWords = {"no", "nope", "nah"};
        const std::set<std::string, std::less<>> kAskWords = {"will", "should", "is", "am", "are", "do", "does", "did", "can"};
        const std::set<std::string, std::less<>> kGoWords = {"tp", "teleport", "teleported", "teleporting", "goto", "go", "come", "visit"};
        const std::set<std::string, std::less<>> kSpeakerWords = {"me", "here", "us", "myself"};
        const std::set<std::string, std::less<>> kFiller = {"a", "an", "the", "some", "please", "me", "us", "of", "to", "for", "can", "could", "would", "will", "you", "i", "and", "with",
                                                            "hey", "okay", "now", "one", "just", "um", "uh", "my", "do", "like", "have", "color", "colored", "size", "here", "item", "items", "i'm", "i'll", "let", "really", "very", "kind", "is", "are", "so", "be", "thing", "in", "on", "at", "another", "more", "extra", "am", "that", "thanks", "thank"};

        std::string Join(const List& list) {
            std::string text;
            for (const std::string& word : list) text += (text.empty() ? "" : " ") + word;
            return text;
        }

        std::string Single(const std::string& word) {
            if (word.size() > 4 && word.ends_with("ves")) return word.substr(0, word.size() - 3) + "f";
            if (word.size() > 4 && word.ends_with("ies")) return word.substr(0, word.size() - 3) + "y";
            if (word.size() > 4 && (word.ends_with("shes") || word.ends_with("ches") || word.ends_with("xes"))) return word.substr(0, word.size() - 2);
            if (word.size() > 3 && word.back() == 's' && word[word.size() - 2] != 's') return word.substr(0, word.size() - 1);
            return word;
        }

        List Singles(const List& list) {
            List result;
            for (const std::string& word : list) result.push_back(Single(word));
            return result;
        }

        std::string Sound(const std::string& word) {
            std::string sound;
            for (std::size_t i = 0; i < word.size(); ++i) {
                const std::string_view rest = std::string_view(word).substr(i);
                char c = rest[0];
                if (rest.starts_with("ph")) c = 'f', ++i;
                else if (rest.starts_with("ck") || rest.starts_with("qu")) c = 'k', ++i;
                else if (rest.starts_with("ce") || rest.starts_with("ci") || rest.starts_with("cy") || c == 'z') c = 's';
                else if (c == 'c' && !rest.starts_with("ch")) c = 'k';
                else if (c == 'x') c = 's';
                else if (c == 'y') c = 'i';
                else if (rest == "e" && sound.size() > 1) break;
                if (sound.empty() || sound.back() != c) sound += c;
            }
            return sound;
        }

        int Apart(const std::string& left, const std::string& right) {
            std::vector<int> row(right.size() + 1);
            for (std::size_t i = 0; i < row.size(); ++i) row[i] = static_cast<int>(i);
            for (std::size_t i = 1; i <= left.size(); ++i) {
                int corner = row[0];
                row[0] = static_cast<int>(i);
                for (std::size_t j = 1; j <= right.size(); ++j) {
                    const int above = row[j];
                    row[j] = std::min({above + 1, row[j - 1] + 1, corner + (left[i - 1] != right[j - 1])});
                    corner = above;
                }
            }
            return row.back();
        }

        struct Named {
            std::string id;
            List words;
            std::vector<List> names;
        };

        std::string SpokenId(const std::string& id) {
            const auto& names = SpokenNames();
            std::string text;
            std::istringstream parts(id.starts_with("item_") ? id.substr(5) : id);
            for (std::string part; std::getline(parts, part, '_');) {
                const auto found = names.find(part);
                if (found != names.end()) part = found->second;
                else if (part.size() == 1 && std::isdigit(static_cast<unsigned char>(part[0]))) part = kNumbers[part[0] - '0'];
                if (!part.empty()) text += (text.empty() ? "" : " ") + part;
            }
            return text;
        }

        List ItemWords(const std::string& text) {
            List words;
            std::string word;
            bool previousUpper = false;
            const auto finish = [&] {
                if (word.empty()) return;
                if (std::all_of(word.begin(), word.end(), [](unsigned char c) { return std::isdigit(c); })) {
                    const List number = Split(Number(std::atoi(word.c_str())));
                    words.insert(words.end(), number.begin(), number.end());
                } else {
                    words.push_back(Single(word));
                }
                word.clear();
                previousUpper = false;
            };
            bool previousDigit = false;
            for (const unsigned char c : text) {
                if (!std::isalnum(c)) {
                    finish();
                    continue;
                }
                const bool upper = std::isupper(c) != 0;
                const bool digit = std::isdigit(c) != 0;
                if (!word.empty() && ((digit != previousDigit) || (upper && !previousUpper && !previousDigit))) finish();
                word += static_cast<char>(std::tolower(c));
                previousUpper = upper;
                previousDigit = digit;
            }
            finish();
            return words;
        }

        const std::vector<Named>& Items() {
            static const std::vector<Named> list = [] {
                std::vector<Named> all;
                for (const std::string& id : Data::items) {
                    List words;
                    std::vector<List> names;
                    const auto add = [&](const std::string& text) {
                        List name = ItemWords(text);
                        if (name.empty() || std::find(names.begin(), names.end(), name) != names.end()) return;
                        names.push_back(name);
                        for (const std::string& word : name) {
                            if (std::find(words.begin(), words.end(), word) == words.end()) words.push_back(word);
                        }
                    };
                    add(SpokenItem(id));
                    add(SpokenId(id));
                    all.push_back({id, std::move(words), std::move(names)});
                }
                return all;
            }();
            return list;
        }

        const Named* Exact(const std::vector<Named>& list, const List& asked) {
            if (asked.empty()) return nullptr;
            const Named* found = nullptr;
            for (const Named& entry : list) {
                for (const List& name : entry.names) {
                    if (name != asked) continue;
                    if (found && found->id != entry.id) return nullptr;
                    found = &entry;
                }
            }
            return found;
        }

        bool Contains(const List& list, const std::string& word) { return std::find(list.begin(), list.end(), word) != list.end(); }

        bool Modifies(const std::string& word) { return kColours.contains(word) || kSizes.contains(word); }

        const Named* Best(const std::vector<Named>& list, const List& asked, float& score) {
            const Named* best = nullptr;
            int most = 0;
            const bool onlyLooks = std::all_of(asked.begin(), asked.end(), Modifies);
            for (const Named& entry : list) {
                int same = 0;
                int real = 0;
                for (const std::string& word : asked) {
                    const bool match = Contains(entry.words, word);
                    same += match;
                    real += match && (onlyLooks || !Modifies(word));
                }
                if (real == 0) continue;
                const int extra = static_cast<int>(std::count_if(asked.begin(), asked.end(), [&](const std::string& word) { return Modifies(word) && !Contains(entry.words, word); }));
                const float points = 2.0f * static_cast<float>(same) / static_cast<float>(entry.words.size() + asked.size() - extra) + (Contains(entry.words, asked.back()) ? 0.001f : 0.0f);
                if (points < score || (points == score && same <= most)) continue;
                score = points;
                most = same;
                best = &entry;
            }
            return best;
        }

        const Named* Inside(const std::vector<Named>& list, const List& said) {
            const Named* best = nullptr;
            for (const Named& entry : list) {
                if (entry.words.empty() || (best && entry.words.size() <= best->words.size()) || std::all_of(entry.words.begin(), entry.words.end(), Modifies)) continue;
                if (std::search(said.begin(), said.end(), entry.words.begin(), entry.words.end()) != said.end()) best = &entry;
            }
            return best;
        }

        bool Any(const List& list, std::initializer_list<const char*> wanted) {
            return std::any_of(wanted.begin(), wanted.end(), [&](const char* word) { return Contains(list, word); });
        }

        bool AnyOf(const List& list, const std::set<std::string, std::less<>>& wanted) {
            return std::any_of(list.begin(), list.end(), [&](const std::string& word) { return wanted.contains(word); });
        }

        std::optional<int> ReadNumber(const List& said, std::size_t& at) {
            std::size_t next = at;
            if (next < said.size() && !said[next].empty() &&
                std::all_of(said[next].begin(), said[next].end(), [](unsigned char ch) { return std::isdigit(ch); })) {
                int value = 0;
                const std::string& token = said[next];
                const auto parsed = std::from_chars(token.data(), token.data() + token.size(), value);
                if (parsed.ec == std::errc{} && parsed.ptr == token.data() + token.size()) {
                    ++next;
                    at = next;
                    return value;
                }
            }
            const auto small = [&](std::size_t index) {
                const auto found = index < said.size() ? std::find(std::begin(kNumbers), std::end(kNumbers), said[index]) : std::end(kNumbers);
                return found == std::end(kNumbers) ? -1 : static_cast<int>(found - std::begin(kNumbers));
            };
            const auto rest = [&] {
                const auto tens = next < said.size() ? kTens.find(said[next]) : kTens.end();
                int more = tens != kTens.end() ? tens->second : std::max(0, small(next));
                next += more > 0;
                if (more >= 20 && small(next) >= 1 && small(next) <= 9) more += small(next++);
                return more;
            };
            int value = small(next);
            const auto tens = next < said.size() ? kTens.find(said[next]) : kTens.end();
            if (tens != kTens.end()) value = tens->second;
            if (value >= 0) {
                ++next;
                if (value >= 20 && value % 10 == 0 && small(next) >= 1 && small(next) <= 9) value += small(next++);
                const bool fifties = value >= 1 && value <= 9 && next < said.size() && (said[next] == "twenty" || kTens.contains(said[next]));
                if (fifties || (value > 0 && next < said.size() && said[next] == "hundred")) {
                    next += !fifties;
                    value = value * 100 + rest();
                }
                if (value > 0 && next < said.size() && said[next] == "dozen") value *= 12, ++next;
            } else if (next < said.size() && (said[next] == "couple" || said[next] == "pair")) {
                value = 2;
                ++next;
            } else if (next < said.size() && (said[next] == "dozen" || said[next] == "hundred")) {
                const bool dozen = said[next++] == "dozen";
                value = dozen ? 12 : 100 + rest();
            }
            if (value < 0) return std::nullopt;
            at = next;
            return value;
        }

        std::optional<int> ReadSum(const List& said) {
            for (std::size_t i = 0; i < said.size(); ++i) {
                std::size_t at = i;
                std::optional<int> total = ReadNumber(said, at);
                if (!total) continue;
                bool any = false;
                while (at + 1 < said.size()) {
                    const std::string& sign = said[at];
                    std::size_t next = at + 1;
                    const std::optional<int> other = sign == "plus" || sign == "minus" || sign == "times" ? ReadNumber(said, next) : std::nullopt;
                    if (!other) break;
                    total = sign == "plus" ? *total + *other : sign == "minus" ? *total - *other : *total * *other;
                    if (std::abs(*total) > 99999) return std::nullopt;
                    at = next;
                    any = true;
                }
                if (any) return total;
                i = at - 1;
            }
            return std::nullopt;
        }

        bool Useful(const std::string& word) {
            static const std::set<std::string> known = [] {
                std::set<std::string> all;
                for (const Named& entry : Items()) all.insert(entry.words.begin(), entry.words.end());
                for (const auto& [name, id] : kNicknames) for (const std::string& part : Split(name)) all.insert(Single(part));
                return all;
            }();
            return known.contains(word) || Modifies(word) || kKindWords.contains(word);
        }

        void Style(Request& request, const List& asked, const List& used) {
            for (const std::string& word : asked) {
                if (Contains(used, word)) continue;
                if (word == "gold") request.hue = kGoldHue;
                if (const auto colour = kColours.find(word); colour != kColours.end()) request.hue = colour->second;
                if (const auto size = kSizes.find(word); size != kSizes.end()) request.size = size->second;
            }
        }

        bool AskedImpossible(const List& said) {
            return Any(said, {"research"}) || (Any(said, {"company", "company's"}) && Any(said, {"coin", "coins", "money", "cash"}));
        }

        const char* AskedBag(const List& said) {
            const auto bag = [](const std::string& word) { return word == "bag" || word == "bags" || word == "sack" || word == "sacks"; };
            const bool canopy = Any(said, {"canopy", "canopycard", "canopycards"});
            const bool cards = Any(said, {"cards", "canopycards"});
            const bool all = Any(said, {"all", "every", "each"});
            const List vhsLetters = {"v", "h", "s"};
            const bool vhs = Any(said, {"vhs"}) || std::search(said.begin(), said.end(), vhsLetters.begin(), vhsLetters.end()) != said.end();
            if (canopy && (cards || (all && Any(said, {"card", "canopycard"})))) return kCanopyCardsBag;
            if (vhs && all) return kVHSTapesBag;
            if (Any(said, {"moneybags"})) return kMoneyBag;
            for (std::size_t i = 0; i < said.size(); ++i) {
                if (!bag(said[i])) continue;
                if (i > 0 && (said[i - 1] == "money" || said[i - 1] == "cash")) return kMoneyBag;
                if (i + 2 >= said.size()) break;
                const std::string inside = Single(said[i + 2]);
                if ((said[i + 1] == "of" || said[i + 1] == "with") && (inside == "money" || inside == "cash" || inside == "gold" || inside == "coin" || inside == "treasure")) return kMoneyBag;
            }
            return Any(said, {"giveaway", "giveaways"}) ? kGiveawayBag : nullptr;
        }

        std::optional<Request> AskedInvention(const List& said) {
            std::string layout;
            if (Any(said, {"tower", "stack", "stacked", "column", "vertical"})) layout = "tower";
            else if (Any(said, {"wall"})) layout = "wall";
            else if (Any(said, {"spiral"})) layout = "spiral";
            else if (Any(said, {"ring", "circle", "circular"})) layout = "ring";
            else if (Any(said, {"stairs", "staircase"})) layout = "stairs";
            else if (Any(said, {"grid"})) layout = "grid";
            else if (Any(said, {"row", "rows", "line", "lined", "side", "next", "each", "other", "eachother", "beside"})) layout = "row";
            else if (Any(said, {"cluster", "pile", "bundle"})) layout = "cluster";
            if (layout.empty()) {
                for (std::size_t i = 0; i + 1 < said.size(); ++i) {
                    const bool inOne = said[i] == "in" && said[i + 1] == "one";
                    const bool sameSpot = (said[i] == "same" && (said[i + 1] == "spot" || said[i + 1] == "position" || said[i + 1] == "place")) ||
                                          (said[i] == "one" && (said[i + 1] == "spot" || said[i + 1] == "position" || said[i + 1] == "place"));
                    if (inOne || sameSpot) {
                        layout = "single";
                        break;
                    }
                }
            }
            if (layout.empty() && Any(said, {"together"})) layout = "cluster";
            if (layout.empty()) return std::nullopt;

            std::optional<int> quantity;
            std::vector<bool> numberPart(said.size(), false);
            for (std::size_t i = 0; i < said.size(); ++i) {
                if (said[i] == "one" && i > 0 && said[i - 1] == "in") continue;
                std::size_t end = i;
                const std::optional<int> number = ReadNumber(said, end);
                if (!number || end == i) continue;
                quantity = number;
                for (std::size_t part = i; part < end; ++part) numberPart[part] = true;
                break;
            }
            if (!quantity || *quantity < 1) return std::nullopt;

            static const std::set<std::string, std::less<>> buildWords = {
                "tower", "stack", "stacked", "column", "vertical", "wall", "spiral", "ring", "circle", "circular",
                "stairs", "staircase", "row", "rows", "line", "lined", "side", "by", "next", "each", "other",
                "eachother", "beside", "grid", "cluster", "pile", "bundle", "together", "invention",
                "in", "one", "all", "same", "spot", "position", "place", "at", "of", "a", "an", "the", "please", "spawn", "spawned", "spawning", "give", "get",
                "make", "summon", "want", "need", "drop", "bring", "hand", "me", "can", "you", "could", "would",
                "will", "just", "hey", "okay", "now"
            };
            List itemWords;
            for (std::size_t i = 0; i < said.size(); ++i) {
                if (numberPart[i] || buildWords.contains(said[i])) continue;
                itemWords.push_back(said[i]);
            }
            List asked = Singles(itemWords);
            if (asked.empty()) return std::nullopt;

            std::string itemID;
            const auto nickname = kNicknames.find(Join(asked));
            const Named* exactItem = Exact(Items(), asked);
            if (nickname != kNicknames.end()) itemID = nickname->second;
            else if (exactItem) itemID = exactItem->id;
            else {
                float score = 0.0f;
                const Named* item = Best(Items(), asked, score);
                if (!item || score < 0.66f) return std::nullopt;
                itemID = item->id;
            }

            Request request;
            request.wish = Wish::Invention;
            request.target = std::move(itemID);
            request.count = *quantity;
            request.layout = std::move(layout);
            return request;
        }

        Request Order(List said, bool sure) {
            if (const std::optional<Request> invention = AskedInvention(said)) return *invention;
            Request request;
            if (const char* bag = AskedBag(said)) {
                request.wish = Wish::Item;
                request.target = bag;
                for (std::size_t i = 0; i < said.size(); ++i) {
                    std::size_t end = i;
                    const std::optional<int> number = ReadNumber(said, end);
                    if (!number) continue;
                    request.count = std::max(1, *number);
                    break;
                }
                if (request.count == 1 && Any(said, {"some", "few"})) request.count = 3;
                return request;
            }
            for (std::size_t i = 0; i < said.size(); ++i) {
                std::size_t end = i;
                const std::optional<int> number = ReadNumber(said, end);
                if (!number) {
                    if (!kFiller.contains(said[i])) break;
                    continue;
                }
                request.count = std::max(1, *number);
                said.erase(said.begin() + static_cast<std::ptrdiff_t>(i), said.begin() + static_cast<std::ptrdiff_t>(end));
                break;
            }
            if (request.count == 1 && Any(said, {"some", "few"})) request.count = 3;
            if (Any(said, {"burger", "burgers"})) return {Wish::Burger};
            std::erase_if(said, [](const std::string& word) {
                return (kFiller.contains(word) || (kSpawnWords.contains(word) && word != "drop" && word != "hand")) && !Useful(word);
            });
            const bool random = !Any(said, {"box", "boxes"}) && AnyOf(said, kRandomWords);
            if (random) std::erase_if(said, [](const std::string& word) { return kRandomWords.contains(word); });
            if (said.empty()) {
                request.wish = random ? Wish::RandomItem : Wish::Confused;
                return request;
            }
            List asked = Singles(said);
            std::erase_if(asked, [](const std::string& word) { return !Useful(word); });
            List plain = asked;
            std::erase_if(plain, Modifies);
            if (plain.size() == 1 && kKindWords.contains(plain[0]) && (random || plain[0] != "explosive")) {
                request.wish = Wish::RandomItem;
                request.target = kKindWords.find(plain[0])->second;
                Style(request, asked, {});
                return request;
            }
            if (random && !plain.empty() && !Choices(Join(plain)).empty()) {
                request.wish = Wish::RandomItem;
                request.target = Join(plain);
                Style(request, asked, {});
                return request;
            }
            if (random && plain.empty()) {
                request.wish = Wish::RandomItem;
                Style(request, asked, {});
                return request;
            }
            if (asked.empty()) {
                request.wish = Wish::UnknownItem;
                request.target = Join(said);
                return request;
            }
            List used;
            float itemScore = 0.0f;
            const Named* item = Best(Items(), asked, itemScore);
            const Named* exactItem = Exact(Items(), asked);
            if (!exactItem && plain != asked) exactItem = Exact(Items(), plain);
            auto nickname = kNicknames.find(Join(asked));
            if (nickname == kNicknames.end()) nickname = kNicknames.find(Join(plain));
            const bool exact = item && itemScore > 0.99f && std::any_of(asked.begin(), asked.end(), [&](const std::string& word) { return Modifies(word) && Contains(item->words, word); });
            const bool whole = item && !plain.empty() && std::all_of(plain.begin(), plain.end(), [&](const std::string& word) { return Contains(item->words, word); });
            if (nickname != kNicknames.end() && !exact) {
                request.wish = Wish::Item;
                request.target = nickname->second;
            } else if (exactItem) {
                request.wish = Wish::Item;
                request.target = exactItem->id;
                used = exactItem->words;
            } else if (item && (sure ? itemScore >= 0.66f || (whole && itemScore >= 0.5f) : itemScore > 0.99f)) {
                request.wish = Wish::Item;
                request.target = item->id;
                used = item->words;
            } else if (const Named* named = sure ? Inside(Items(), asked) : nullptr) {
                request.wish = Wish::Item;
                request.target = named->id;
                used = named->words;
            } else if (item && sure && itemScore >= 0.3f) {
                request.wish = Wish::Maybe;
                request.target = item->id;
                used = item->words;
            } else {
                request.wish = Wish::UnknownItem;
                request.target = Join(said);
            }
            Style(request, asked, used);
            return request;
        }

        Request FollowUp(const List& said, const Request& last) {
            if (last.wish != Wish::Item && last.wish != Wish::RandomItem) return {};
            Request request = last;
            bool again = false;
            bool points = false;
            bool changes = false;
            std::optional<int> number;
            for (std::size_t i = 0; i < said.size(); ++i) {
                const std::string& word = said[i];
                again |= kAgainWords.contains(word);
                points |= kPointWords.contains(word);
                if (const auto step = kSteps.find(word); step != kSteps.end()) {
                    request.size = std::clamp(request.size + step->second, -0.8f, 1.0f);
                    changes = again = true;
                } else if (const auto colour = kColours.find(word); colour != kColours.end()) {
                    request.hue = colour->second;
                    changes = true;
                } else if (word == "gold") {
                    request.hue = kGoldHue;
                    changes = true;
                } else if (const auto size = kSizes.find(word); size != kSizes.end()) {
                    request.size = size->second;
                    changes = true;
                } else {
                    std::size_t end = i;
                    if (const std::optional<int> value = ReadNumber(said, end)) {
                        number = value;
                        i = end - 1;
                    } else if (!kAgainWords.contains(word) && !kPointWords.contains(word) && !kFiller.contains(word) && !kSpawnWords.contains(word)) {
                        return {};
                    }
                }
            }
            if (!again && !(points && changes)) return {};
            if (number) request.count = std::max(1, *number);
            else if (Any(said, {"another", "more"})) request.count = 1;
            return request;
        }

        bool MentionsRival(const List& said) {
            for (std::size_t i = 0; i + 1 < said.size(); ++i) if (said[i] == "blue" && Single(said[i + 1]) == "star") return true;
            return false;
        }

        struct Turn {
            int way = -1;
            bool sure = false;
            List rest;
        };

        Turn ReadTurn(const List& said) {
            Turn turn;
            const bool verb = AnyOf(said, kTurnWords);
            for (std::size_t i = 0; i < said.size(); ++i) {
                const std::string& word = said[i];
                if (kModFiller.contains(word) || kTurnWords.contains(word)) continue;
                const bool misheard = word == "of" && verb && (i + 1 == said.size() || (i > 0 && kTurnWords.contains(said[i - 1])));
                const auto switches = kSwitchWords.find(word);
                const auto presses = kPressWords.find(word);
                if (word == "on" || word == "off" || misheard) {
                    turn.way = word == "on" ? kTurnOn : kTurnOff;
                    turn.sure |= verb;
                } else if (switches != kSwitchWords.end()) {
                    turn.way = switches->second;
                    turn.sure = true;
                } else if (presses != kPressWords.end() && turn.way < 0 && turn.rest.empty()) {
                    turn.way = presses->second;
                } else {
                    turn.rest.push_back(Single(word));
                }
            }
            return turn;
        }

        bool Failed(const Request& request) {
            switch (request.wish) {
                case Wish::None: case Wish::Confused: case Wish::UnknownMod: case Wish::UnknownItem: case Wish::UnknownPlayer: case Wish::Maybe: case Wish::AskItem: case Wish::AskPlayer: return true;
                default: return false;
            }
        }
    }

    List Split(const std::string& text) {
        std::istringstream stream(text);
        return {std::istream_iterator<std::string>(stream), {}};
    }

    std::string Number(int value) {
        if (value < 0) return "minus " + Number(-value);
        if (value <= 20) return kNumbers[value];
        if (value >= 1000) return Number(value / 1000) + " thousand" + (value % 1000 ? " " + Number(value % 1000) : "");
        if (value >= 100) return Number(value / 100) + " hundred" + (value % 100 ? " " + Number(value % 100) : "");
        const auto tens = std::find_if(kTens.begin(), kTens.end(), [&](const auto& entry) { return entry.second == value / 10 * 10; });
        return (tens == kTens.end() ? "twenty" : tens->first) + (value % 10 ? std::string(" ") + kNumbers[value % 10] : "");
    }

    std::string Plural(const std::string& name) {
        const auto ends = [&](std::string_view with) { return name.ends_with(with); };
        if (name.size() < 2 || ends("fish") || ends("ammo") || ends("beans")) return name;
        if (name.back() == 'y' && std::string_view("aeiou").find(name[name.size() - 2]) == std::string_view::npos) return name.substr(0, name.size() - 1) + "ies";
        return name + (ends("s") || ends("x") || ends("ch") || ends("sh") ? "es" : "s");
    }

    List Choices(const std::string& kind) {
        List found;
        if (const auto known = kKinds.find(kind); known != kKinds.end()) found = known->second;
        if (const auto catalog = Data::itemKinds.find(kind); catalog != Data::itemKinds.end()) {
            for (const std::string& id : catalog->second) {
                if (std::find(found.begin(), found.end(), id) == found.end()) found.push_back(id);
            }
        }
        if (!found.empty()) return found;
        const List wanted = Split(kind);
        for (const Named& entry : Items()) {
            if (std::all_of(wanted.begin(), wanted.end(), [&](const std::string& word) { return Contains(entry.words, word); })) found.push_back(entry.id);
        }
        return found;
    }

    bool Harmful(const std::string& id) {
        for (const char* part : {"grenade", "bomb", "dynamite", "c4", "landmine", "tripwire", "seamine", "boomfish", "explosive", "flashbang", "flamethrower", "molotov", "new_year_ball", "rpg_barrage", "laser_bomb"}) {
            if (id.find(part) != std::string::npos) return true;
        }
        return false;
    }

    std::string SpokenItem(const std::string& id) {
        const auto spoken = SpokenItems().find(id);
        if (spoken != SpokenItems().end()) return std::string(spoken->second);
        const auto found = Data::itemNames.find(id);
        return found == Data::itemNames.end() ? SpokenId(id) : found->second;
    }

    void Words::Set(List list) {
        known.clear();
        all = std::move(list);
        for (const std::string& word : all) known.insert(word);
    }

    bool Words::Load(const std::string& graph) {
        constexpr std::int32_t kMagic = 2125658996;
        std::ifstream file(graph, std::ios::binary);
        std::string head(4096, '\0');
        file.read(head.data(), static_cast<std::streamsize>(head.size()));
        const std::size_t start = head.find(std::string(reinterpret_cast<const char*>(&kMagic), sizeof kMagic));
        if (start == std::string::npos) return false;
        file.clear();
        file.seekg(static_cast<std::streamoff>(start + sizeof kMagic));
        const auto text = [&] {
            std::int32_t size = 0;
            file.read(reinterpret_cast<char*>(&size), sizeof size);
            std::string value(file && size >= 0 && size < 1024 ? static_cast<std::size_t>(size) : 0, '\0');
            file.read(value.data(), static_cast<std::streamsize>(value.size()));
            return value;
        };
        text();
        std::int64_t sizes[2] = {};
        file.read(reinterpret_cast<char*>(sizes), sizeof sizes);
        if (!file || sizes[1] <= 0 || sizes[1] > 1000000) return false;
        List list;
        list.reserve(static_cast<std::size_t>(sizes[1]));
        for (std::int64_t i = 0; i < sizes[1] && file; ++i) {
            list.push_back(text());
            file.seekg(sizeof(std::int64_t), std::ios::cur);
        }
        if (!file) return false;
        Set(std::move(list));
        return true;
    }

    List Words::Nearest(const std::string& word) const {
        const std::string wanted = Sound(word);
        const int limit = std::max(1, static_cast<int>(wanted.size()) / 3);
        std::vector<std::pair<int, const std::string*>> close;
        for (const std::string& other : all) {
            if (other.size() < 2 || other.size() + 3 < word.size() || other.size() > word.size() + 3 || !std::isalpha(static_cast<unsigned char>(other[0]))) continue;
            const std::string sound = Sound(other);
            if (sound.empty() || std::abs(static_cast<int>(sound.size()) - static_cast<int>(wanted.size())) > limit) continue;
            const int apart = Apart(wanted, sound) * 2 + (sound[0] != wanted[0]);
            if (apart <= limit * 2) close.emplace_back(apart, &other);
        }
        const std::size_t count = std::min<std::size_t>(3, close.size());
        std::partial_sort(close.begin(), close.begin() + static_cast<std::ptrdiff_t>(count), close.end(), [](const auto& left, const auto& right) { return left.first < right.first; });
        List result;
        for (std::size_t i = 0; i < count; ++i) result.push_back(*close[i].second);
        return result;
    }

    void Brain::Sounds(const std::string& token, std::vector<List>& spoken) const {
        if (words.Has(token)) return spoken.push_back({token});
        for (std::size_t i = token.size() > 5 ? token.size() - 3 : 0; i >= 3; --i) {
            if (!words.Has(std::string_view(token).substr(0, i)) || !words.Has(std::string_view(token).substr(i))) continue;
            spoken.push_back({token.substr(0, i)});
            spoken.push_back({token.substr(i)});
            return;
        }
        List close = words.Nearest(token);
        if (!close.empty()) spoken.push_back(std::move(close));
    }

    bool Brain::SetName(const std::string& name) {
        List tokens;
        std::string token;
        const auto finish = [&] {
            if (!token.empty()) tokens.push_back(token);
            token.clear();
        };
        const auto digit = [](char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; };
        bool wasUpper = false;
        for (const char c : name) {
            const auto letter = static_cast<unsigned char>(c);
            if (letter >= 128 || !std::isalnum(letter)) {
                finish();
                wasUpper = false;
                continue;
            }
            const bool upper = std::isupper(letter);
            if (!token.empty() && (digit(token.back()) != digit(c) || (upper && !wasUpper))) finish();
            token += static_cast<char>(std::tolower(letter));
            wasUpper = upper;
        }
        finish();
        const bool anyLong = std::any_of(tokens.begin(), tokens.end(), [&](const std::string& entry) { return entry.size() > 2 && !digit(entry[0]); });
        numbered = anyLong && std::any_of(tokens.begin(), tokens.end(), [&](const std::string& entry) { return digit(entry[0]); });

        std::vector<List> spoken;
        for (const std::string& entry : tokens) {
            if (spoken.size() >= 5) break;
            if (digit(entry[0])) {
                if (!anyLong) for (const std::string& word : Split(Number(std::atoi(entry.substr(0, 4).c_str())))) spoken.push_back({word});
            } else if (anyLong && entry.size() < 3 && entry.find_first_of("aeiouy") == std::string::npos) {
                continue;
            } else if (words.Has(entry) || (entry.size() > 2 && entry.find_first_of("aeiouy") != std::string::npos)) {
                Sounds(entry, spoken);
            } else if (entry.size() < 5) {
                for (const char c : entry) if (words.Has(std::string_view(&c, 1))) spoken.push_back({std::string(1, c)});
            }
        }
        for (List& choices : spoken) if (Contains(choices, "bot")) choices.push_back("boat");
        const bool heard = !spoken.empty();
        called = heard ? std::move(spoken) : std::vector<List>{{"blood"}, {"bot", "boat"}};
        return heard;
    }

    std::string Brain::WakeWords() const {
        List list;
        for (const List& choices : called) list.push_back(choices.front());
        return Join(list);
    }

    bool Brain::Called(const List& said, std::size_t& start, std::size_t& end) const {
        const auto same = [&](std::size_t part, std::size_t at) { return Contains(called[part], said[at]) || Contains(called[part], Single(said[at])); };
        const auto numberWord = [](const std::string& word) { return kTens.contains(word) || word == "hundred" || word == "thousand" || std::find(std::begin(kNumbers), std::end(kNumbers), word) != std::end(kNumbers); };
        const auto special = [&](const std::string& word) {
            return word.size() > 3 && !Useful(word) && !numberWord(word) && !kFiller.contains(word) && !kSpawnWords.contains(word) && !kGoWords.contains(word) && !kCleanWords.contains(word) && !kAskWords.contains(word) &&
                   !kRandomWords.contains(word) && !kAgainWords.contains(word) && !kPointWords.contains(word);
        };
        const auto greeted = [&](std::size_t at) { return at == 0 || Any({said[at - 1]}, {"hey", "okay", "hi", "hello"}); };
        const auto polite = [](const std::string& word) { return word == "please" || word == "now"; };
        const auto found = [&](std::size_t at, std::size_t size) {
            start = at;
            end = at + size;
            while (numbered && end < said.size() && numberWord(said[end])) ++end;
            return true;
        };
        const bool distinct = std::all_of(called[0].begin(), called[0].end(), special);
        for (std::size_t i = said.size(); i-- > 0;) {
            if (i + called.size() > said.size()) continue;
            bool whole = true;
            for (std::size_t part = 0; part < called.size() && whole; ++part) whole = same(part, i + part);
            if (!whole) continue;
            const bool about = i > 0 && Any({said[i - 1]}, {"to", "for", "give", "bring", "hi", "hello", "bye"}) && !Player(List(said.begin() + static_cast<std::ptrdiff_t>(i), said.begin() + static_cast<std::ptrdiff_t>(i + called.size())), 0.6f).empty();
            if (about) continue;
            const bool last = std::all_of(said.begin() + static_cast<std::ptrdiff_t>(i + 1), said.end(), polite) && i > 0 && !kFiller.contains(said[i - 1]) && !kSpawnWords.contains(said[i - 1]) && !Modifies(said[i - 1]) && !numberWord(said[i - 1]);
            if (called.size() > 1 || distinct || greeted(i) || last) return found(i, called.size());
        }
        if (called.size() < 2 || !distinct) return false;
        for (std::size_t i = 0; i < said.size(); ++i) if (Contains(called[0], said[i]) && greeted(i)) return found(i, 1);
        return false;
    }

    void Brain::SetPlayers(const List& names) {
        std::map<std::string, std::vector<List>> next;
        for (const std::string& name : names) {
            if (const auto known = players.find(name); known != players.end()) {
                next.insert(*known);
                continue;
            }
            List tokens;
            std::string token;
            const auto finish = [&] {
                if (!token.empty()) tokens.push_back(token);
                token.clear();
            };
            bool wasUpper = false;
            for (const char c : name) {
                const auto letter = static_cast<unsigned char>(c);
                if (letter >= 128 || !std::isalpha(letter)) {
                    finish();
                    wasUpper = false;
                    continue;
                }
                const bool upper = std::isupper(letter);
                if (upper && !wasUpper) finish();
                token += static_cast<char>(std::tolower(letter));
                wasUpper = upper;
            }
            finish();
            const bool anyLong = std::any_of(tokens.begin(), tokens.end(), [](const std::string& entry) { return entry.size() > 2; });
            if (anyLong) std::erase_if(tokens, [](const std::string& entry) { return entry.size() < 3; });
            else if (!tokens.empty()) tokens = {std::string()};
            if (!anyLong && !tokens.empty()) {
                tokens[0].clear();
                for (const char c : name) if (std::isalpha(static_cast<unsigned char>(c))) tokens[0] += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }

            std::vector<List> spoken;
            for (const std::string& entry : tokens) Sounds(entry, spoken);
            next[name] = std::move(spoken);
        }
        players = std::move(next);
    }

    void Brain::SetMods(const List& names) {
        mods.clear();
        for (const std::string& name : names) {
            Control control{name};
            const auto known = kSpokenMods.find(name);
            for (std::string text : known != kSpokenMods.end() ? known->second : List{name}) {
                for (char& c : text) c = c == '&' || std::isalnum(static_cast<unsigned char>(c)) ? static_cast<char>(std::tolower(static_cast<unsigned char>(c))) : ' ';
                List phrase;
                std::vector<List> parts;
                for (const std::string& token : Split(text)) {
                    if (token == "&") phrase.push_back("and");
                    else if (kModFiller.contains(token)) phrase.push_back(token);
                    else Sounds(token, parts);
                    if (!parts.empty() && token != "&" && !kModFiller.contains(token)) phrase.push_back(parts.back().front());
                }
                if (parts.empty()) continue;
                control.phrases.push_back(Join(phrase));
                control.spoken.push_back(std::move(parts));
            }
            if (!control.spoken.empty()) mods.push_back(std::move(control));
        }
    }

    const Brain::Control* Brain::Match(const List& asked, float least) const {
        const Control* best = nullptr;
        std::size_t longest = 0;
        if (least < 0.9f) {
            for (const Control& control : mods) {
                for (const std::vector<List>& parts : control.spoken) {
                    const auto same = [](const std::string& word, const List& choices) { return Contains(choices, word) || Contains(Singles(choices), word); };
                    if (parts.size() <= longest || std::search(asked.begin(), asked.end(), parts.begin(), parts.end(), same) == asked.end()) continue;
                    longest = parts.size();
                    best = &control;
                }
            }
            if (best) return best;
        }
        float most = 0.0f;
        bool tied = false;
        for (const Control& control : mods) {
            for (const std::vector<List>& parts : control.spoken) {
                const auto same = std::count_if(parts.begin(), parts.end(), [&](const List& choices) {
                    return std::any_of(choices.begin(), choices.end(), [&](const std::string& word) { return Contains(asked, word) || Contains(asked, Single(word)); });
                });
                const float points = 2.0f * static_cast<float>(same) / static_cast<float>(parts.size() + asked.size());
                if (points < most || same == 0) continue;
                tied = points == most && best != &control;
                most = points;
                best = &control;
            }
        }
        return most >= least && !tied ? best : nullptr;
    }

    std::vector<Request> Brain::Switches(const List& said, Level level) const {
        constexpr float kExact = 0.99f;
        constexpr float kClose = 0.66f;
        constexpr std::size_t kMost = 6;
        if (mods.empty()) return {};
        List whole;
        for (const std::string& word : said) if (!kModFiller.contains(word)) whole.push_back(Single(word));
        if (!whole.empty() && kPressWords.contains(whole.front())) {
            if (const Control* exact = Match(whole, kExact)) return {{Wish::Switch, exact->name, kFlip}};
        }
        const Turn all = ReadTurn(said);
        if (all.way < 0) return {};
        const bool off = all.sure && all.way == kTurnOff;
        if (all.rest.empty()) return off && level == Level::Named ? std::vector<Request>{{Wish::Switch, "Blood Bot", kTurnOff}} : std::vector<Request>{};
        if (off && std::all_of(all.rest.begin(), all.rest.end(), [](const std::string& word) { return word == "everything" || word == "all"; })) return {{Wish::Switch, kEveryone, kTurnOff}};
        if (const Control* exact = Match(all.rest, kExact)) return {{Wish::Switch, exact->name, all.way}};

        std::vector<List> clauses(1);
        for (const std::string& word : said) {
            const bool joins = word == "and" || word == "then" || word == "also" || word == "plus";
            const bool next = word == "on" || word == "off";
            const Turn before = joins || !next ? Turn{} : ReadTurn(clauses.back());
            if (joins || (before.way >= 0 && !before.rest.empty())) clauses.emplace_back();
            if (!joins) clauses.back().push_back(word);
        }
        std::vector<Request> found;
        Turn last = all;
        for (const List& clause : clauses) {
            Turn turn = ReadTurn(clause);
            const bool own = turn.way >= 0;
            if (!own) turn.way = last.way;
            turn.sure |= last.sure;
            last = turn;
            if (turn.rest.empty() || found.size() >= kMost) continue;
            const Control* mod = Match(turn.rest, turn.sure && level != Level::Chat ? kClose : kExact);
            if (mod) {
                const bool again = std::any_of(found.begin(), found.end(), [&](const Request& request) { return request.target == mod->name; });
                if (!again) found.push_back({Wish::Switch, mod->name, turn.way});
            } else if (own && turn.sure && level != Level::Chat) {
                found.push_back({Wish::UnknownMod, Join(turn.rest)});
            }
        }
        return found;
    }

    std::string Brain::Player(const List& said, float least) const {
        std::string best;
        float score = 0.0f;
        for (const auto& [player, parts] : players) {
            if (parts.empty()) continue;
            float same = 0.0f;
            for (const List& choices : parts) same += std::any_of(choices.begin(), choices.end(), [&](const std::string& word) { return Contains(said, word); });
            same /= static_cast<float>(parts.size());
            if (same <= score) continue;
            score = same;
            best = player;
        }
        return score >= least ? best : std::string();
    }

    bool Brain::Named(const std::string& player, const std::string& word) const {
        const auto found = players.find(player);
        return found != players.end() && std::any_of(found->second.begin(), found->second.end(), [&](const List& choices) { return Contains(choices, word); });
    }

    List Brain::Phrases() const {
        std::set<std::string> phrases = {"[unk]"};
        List names = {""};
        for (const List& choices : called) {
            List longer;
            for (const std::string& start : names) for (const std::string& word : choices) if (longer.size() < 24) longer.push_back(start + (start.empty() ? "" : " ") + word);
            names = std::move(longer);
        }
        for (const std::string& name : names) for (const char* before : {"", "hey ", "okay "}) phrases.insert(before + name);
        const std::string wake = WakeWords();
        for (const List& choices : called) phrases.insert(choices.begin(), choices.end());
        const auto add = [&](const std::string& phrase) {
            const List parts = Split(phrase);
            if (!parts.empty() && std::all_of(parts.begin(), parts.end(), [&](const std::string& word) { return words.Has(word); })) phrases.insert(phrase);
            for (const std::string& word : parts) if (words.Has(word)) phrases.insert(word);
        };
        for (const char* phrase : {"tp to me", "teleport to me", "tp to", "teleport to", "come here", "go to", "go back", "tp back", "go away", "spawn a", "spawn me a", "give me a", "can you spawn", "can i get a", "can i have a",
                                   "i want a", "spawn an", "what can you do", "who are you", "tell me a joke", "thank you", "thanks", "be quiet", "shut up", "stop talking", "hello", "hi", "help", "something random",
                                   "random item", "anything", "surprise me", "some", "few", "please", "the", "and", "with", "item", "what", "how", "why", "yes", "no", "t p", "stuff",
                                   "another one", "one more", "two more", "do it again", "same thing", "same for me", "make it bigger", "make it smaller", "a bigger one", "a red one", "the usual", "but", "then", "also",
                                   "delete it", "delete that", "delete everything", "clean up", "get rid of", "undo", "remove", "never mind", "nevermind", "cancel", "don't", "yeah", "yep", "sure", "nope",
                                   "where is", "where's", "where are you", "who is here", "who's here", "how many players", "how many people", "what time is it", "flip a coin", "company coins", "company coin", "give me company coins", "research points", "research point", "give me research points", "roll a dice", "pick a number",
                                   "plus", "minus", "times", "what is my name", "what's my name", "who am i", "what's your name", "what did you say", "say that again", "repeat that", "do you have a", "what do you have",
                                   "what's on the menu", "say hi to", "say hello to", "say bye to", "blue star", "roast blue star", "do you like blue star", "are you better than blue star", "say sorry to blue star", "be nice to blue star", "be friends with", "peace", "who made you", "what's your github", "git hub", "github link", "what's your discord", "discord link", "the link", "links", "download", "website", "source code", "contact", "where can i get this menu", "mod menu", "how old are you", "how are you", "are you a robot", "are you real", "are you human",
                                   "i love you", "i hate you", "good bot", "bad bot", "good job", "you're stupid", "you're dumb", "you're cool", "awesome", "goodbye", "bye", "good morning", "good night",
                                   "tell me a fact", "sing a song", "should i", "will i", "am i", "is it", "does", "did", "give everyone a", "everybody", "someone", "nearest player", "closest player", "random player",
                                   "something to eat", "something to drink", "i'm hungry", "i'm thirsty", "i'm bored", "for", "on", "couple of", "a dozen", "pair of", "hundred", "any", "whatever", "hand me a", "in", "instead",
                                   "giveaway", "giveaways", "giveaway bag", "giveaway bags", "a giveaway bag", "do a giveaway", "start a giveaway", "host a giveaway", "give away", "bag", "bags", "money bag", "money bags", "a money bag", "bag of money", "bags of money", "a bag of money", "bag of cash", "cash bag", "bag of gold", "bags of gold", "sack of money", "moneybags", "hundred and fifty", "two hundred and fifty",
                                   "canopy card", "canopy cards", "all canopy card", "all canopy cards", "all the canopy cards", "every canopy card", "every canopy cards", "spawn all canopy cards", "golden bag of canopy cards",
                                   "vhs tape", "vhs tapes", "all vhs tape", "all vhs tapes", "all the vhs tapes", "every vhs tape", "spawn all vhs tapes",
                                   "v h s tape", "v h s tapes", "all v h s tapes", "spawn all v h s tapes",
                                   "tower of", "stack of", "stacked", "column of", "wall of", "spiral of", "ring of",
                                   "circle of", "stairs of", "staircase of", "row of", "line of", "grid of",
                                   "side by side", "next to each other", "next to eachother", "in one", "all in one",
                                   "in one position", "in one spot", "in one place", "all in one spot", "all in one place",
                                   "in the same position", "in the same spot", "at the same position", "at the same spot",
                                   "cluster of", "pile of", "bundle of",
                                   "together", "keycard", "key cards",
            }) {
            add(phrase);
            add(wake + " " + phrase);
        }
        for (const char* noun : {
                 "robot", "boat", "ship", "raft", "car", "truck", "plane", "airplane", "helicopter", "submarine", "tank", "house",
                 "castle", "bridge", "train", "bicycle", "bike", "motorcycle", "drone", "spaceship", "rocket", "sword", "shield",
                 "armor", "dinosaur", "dog", "cat", "horse", "bird", "bee", "monster", "dragon", "statue", "person", "human",
                 "gorilla", "chair", "table", "bed", "door", "roof", "tree", "flower", "pillow", "computer", "phone",
                 "dildo", "bill", "dough", "money", "bag", "cash", "robot", "giant", "monster"
             }) {
            add(wake + " " + noun);
            add(wake + " " + noun + "s");
            for (const char* before : {"build a", "make a", "create a", "construct a", "craft a", "assemble a", "spawn a", "spawn", "summon a",
                                       "give me a", "give me", "get me a", "bring me a", "i want a", "i need a", "can you build a", "can you make a",
                                       "can you spawn a", "can you spawn"}) {
                add(wake + " " + before + " " + noun);
                add(wake + " " + before + " " + noun + "s");
            }
        }
        add(wake + " bill dough");
        add(wake + " spawn bill dough");
        add(wake + " spawn a bill dough");
        for (int value = 1; value <= 250; ++value) {
            const std::string number = Number(value);
            for (const char* item : {"money bag", "money bags", "bag of money", "bags of money", "cash bag", "cash bags"}) {
                for (const char* action : {"spawn", "give me", "get me", "bring me"}) {
                    add(wake + " " + action + " " + number + " " + item);
                }
            }
        }
        for (const char* number : kNumbers) add(wake + " spawn " + number);
        for (const auto& [name, value] : kTens) add(wake + " spawn " + name);
        for (int value = 1; value <= 250; ++value) {
            const std::string number = Number(value);
            add(wake + " " + number);
            for (const char* layout : {"tower of", "stack of", "column of", "wall of", "spiral of", "ring of", "circle of", "stairs of", "staircase of", "row of", "line of", "grid of", "cluster of", "pile of", "bundle of"}) {
                add(wake + " " + layout + " " + number);
            }
            add(wake + " spawn " + number + " in one");
            add(wake + " spawn " + number + " all in one");

        }
        for (const auto& [name, hue] : kColours) add(name);
        for (const auto& [name, size] : kSizes) add(name);
        for (const auto& [name, step] : kSteps) add(name);
        for (const auto& [name, same] : kSame) add(name);
        for (const auto& [name, id] : kNicknames) add(name);
        for (const auto& [name, kind] : kKindWords) {
            add(name);
            add(name + "s");
        }
        for (const auto& group : {kSpawnWords, kGoWords}) for (const std::string& word : group) add(word);
        for (const struct Named& item : Items()) {
            for (const List& alias : item.names) {
                const std::string name = Join(alias);
                for (const char* before : {" spawn a ", " spawn "}) add(wake + before + name);
                if (name == "dildo") {
                    add("bill dough");
                    add(wake + " spawn a bill dough");
                    add(wake + " spawn bill dough");
                }
                add(name + " and a");
                for (const std::string& word : alias) if (word.size() > 2 && words.Has(word + "s")) add(word + "s");
            }
        }
        for (const auto& [name, parts] : players) for (const List& choices : parts) for (const std::string& word : choices) add(word);
        for (const auto& [name, parts] : players) {
            List spoken;
            for (const List& choices : parts) spoken.push_back(choices.front());
            for (const char* before : {" teleport to ", " tp to "}) add(wake + before + Join(spoken));
        }
        if (mods.empty()) return {phrases.begin(), phrases.end()};
        for (const char* phrase : {"turn on", "turn off", "switch on", "switch off", "turn off all mods", "turn off everything", "turn everything off", "disable all mods", "all mods", "mod"}) add(phrase);
        for (const auto& [name, way] : kSwitchWords) add(name);
        for (const auto& [name, way] : kPressWords) add(name);
        for (const Control& control : mods) {
            for (const std::string& phrase : control.phrases) for (const char* before : {" turn on ", " turn off ", " press "}) add(wake + before + phrase + " and");
            if (control.name == "Every Item = Integer Limit") {
                for (const std::string& phrase : control.phrases) {
                    for (const char* before : {" turn on ", " turn off ", " enable ", " disable ", " activate ", " deactivate "}) {
                        add(wake + before + phrase);
                    }
                }
            }
            for (const std::vector<List>& parts : control.spoken) for (const List& choices : parts) for (const std::string& word : choices) add(word);
        }
        return {phrases.begin(), phrases.end()};
    }

    Request Brain::Question(const List& said) const {
        const auto has = [&](std::initializer_list<const char*> wanted) { return Any(said, wanted); };
        const auto all = [&](std::initializer_list<const char*> wanted) { return std::all_of(wanted.begin(), wanted.end(), [&](const char* word) { return Contains(said, word); }); };
        const bool verb = AnyOf(said, kSpawnWords) || AnyOf(said, kGoWords);

        if (has({"nevermind", "cancel"}) || all({"never", "mind"}) || (has({"don't", "never"}) && verb)) return {Wish::Cancel};
        if (AskedImpossible(said)) return {Wish::Impossible};
        if (AskedBag(said)) return {};
        const bool itemIntent = Any(said, {"spawn", "spawned", "spawning", "summon"}) ||
                                (AnyOf(said, kSpawnWords) && std::any_of(said.begin(), said.end(), [](const std::string& word) { return Useful(word); }));
        if (itemIntent) return {};
        if (has({"discord", "contact"})) return {Wish::Discord};
        if (has({"github", "link", "links", "download", "website"}) || all({"git", "hub"}) || all({"source", "code"})) return {Wish::GitHub};
        if (has({"menu"}) && has({"get", "this", "your", "mod"}) && !has({"what's", "on"})) return {Wish::GitHub};
        if (const std::optional<int> total = ReadSum(said)) return {Wish::Sum, "", *total};
        if (has({"joke", "jokes"})) return {Wish::Joke};
        if (has({"fact", "facts"})) return {Wish::Fact};
        if (has({"sing", "song"})) return {Wish::Sing};
        if (all({"flip", "coin"})) return {Wish::Coin};
        if ((has({"roll"}) && !AnyOf(said, kSpawnWords)) || all({"pick", "number"})) return {Wish::Dice};
        if (has({"repeat"}) || all({"say", "again"}) || all({"did", "say"})) return {Wish::Repeat};
        if (has({"say", "tell"}) && has({"hi", "hello", "bye", "goodbye"})) {
            const std::string player = Player(said, 0.3f);
            if (!player.empty()) return {Wish::Greet, player, has({"bye", "goodbye"}) ? 0 : 1};
        }
        if (has({"time"}) && has({"what", "what's", "tell"})) return {Wish::Time};
        if (has({"where", "where's"})) {
            const std::string player = Player(said, 0.3f);
            if (!player.empty()) return {Wish::WhereIs, player};
            return {has({"you"}) ? Wish::Who : Wish::UnknownPlayer};
        }
        if (has({"who", "who's"}) && has({"here", "playing", "online"})) return {Wish::WhoIsHere};
        if (all({"how", "many"}) && has({"player", "players", "people"})) return {Wish::WhoIsHere};
        if (all({"my", "name"}) || all({"who", "am"})) return {Wish::MyName};
        if (has({"who"}) && has({"made", "created", "built"})) return {Wish::Maker};
        for (std::size_t i = 0; i + 1 < said.size(); ++i) {
            if (said[i] != "you" || (said[i + 1] != "have" && said[i + 1] != "got")) continue;
            if (has({"what"})) return {Wish::Menu};
            Request request = Order(List(said.begin() + static_cast<std::ptrdiff_t>(i) + 2, said.end()), true);
            if (request.wish == Wish::Item) request.wish = Wish::Have;
            return request;
        }
        if (has({"menu"})) return {Wish::Menu};
        const bool wonders = said.size() >= 2 && kAskWords.contains(said[0]) && (said[0] != "do" || said[1] == "you" || said[1] == "i" || said[1] == "we" || said[1] == "they");
        if (wonders && said[0] != "can" && said[0] != "do" && said[1] != "you" && !AnyOf(said, kSpawnWords)) return {Wish::EightBall};
        if (has({"who", "who's"}) || all({"your", "name"})) return {Wish::Who};
        if (all({"how", "old"})) return {Wish::Age};
        if (all({"how", "you"})) return {Wish::HowAreYou};
        if (has({"help"}) || (has({"what"}) && has({"do"}))) return {Wish::Help};
        if (has({"stupid", "dumb", "bad", "hate"})) return {Wish::Insult};
        if (has({"robot", "real", "human", "alive"}) && has({"you", "you're"})) return {Wish::Robot};
        if (has({"love"}) && has({"you"})) return {Wish::Love};
        if (has({"quiet", "shut", "stop"})) return {Wish::Quiet};
        if (has({"thanks", "thank"})) return {Wish::Thanks};
        if (has({"bye", "goodbye", "night"})) return {Wish::Bye};
        if (has({"hello", "hi", "morning"})) return {Wish::Hello};
        if (said.size() <= 4 && has({"good", "cool", "awesome", "nice", "funny"})) return {Wish::Praise};
        if (wonders) return {Wish::EightBall};
        return {};
    }

    Request Brain::Go(const List& rest) const {
        const std::string found = Player(rest, 0.3f);
        const bool speaker = AnyOf(rest, kSpeakerWords);
        if (!found.empty()) {
            const bool bring = rest.size() >= 3 && rest.back() == "me" && rest[rest.size() - 2] == "to" && Named(found, rest[0]);
            return {bring ? Wish::CantBring : Wish::ToPlayer, found};
        }
        if (Any(rest, {"back"})) return {Wish::GoBack};
        if (Any(rest, {"away"})) return {Wish::Bye};
        if (Any(rest, {"nearest", "closest"})) return {Wish::NearestPlayer};
        if (Any(rest, {"random", "someone", "somebody", "anyone"})) return {Wish::RandomPlayer};
        if (speaker) return {Wish::ToSpeaker};
        List asked = rest;
        std::erase_if(asked, [](const std::string& word) { return kFiller.contains(word); });
        return {asked.empty() ? Wish::AskPlayer : Wish::UnknownPlayer, Join(asked)};
    }

    Request Brain::Clause(List said, const std::string& verb, Level level, const Memory& memory) const {
        const bool chat = level == Level::Chat;
        const auto acts = [&](const std::string& word) { return (kSpawnWords.contains(word) || kGoWords.contains(word)) && (!chat || kChatVerbs.contains(word)); };
        auto found = std::find_if(said.begin(), said.end(), acts);
        if (Any(said, {"clean"}) && Any(said, {"up"}) && said.size() == 2) return {Wish::Recovery};
        if (AnyOf(said, kCleanWords)) return {Wish::Clean, Any(said, {"everything", "all", "up"}) ? "all" : "last"};
        const Request follow = FollowUp(said, memory.last);
        if (follow.wish != Wish::None) return follow;
        if (found == said.end()) {
            const Request question = Question(said);
            if (question.wish != Wish::None) return question;
        }

        const std::string action = found != said.end() ? *found : verb;
        List rest(found != said.end() ? found + 1 : said.begin(), said.end());
        if (kGoWords.contains(action)) {
            if (action == "come" && !Any(rest, {"back"}) && Player(rest, 0.3f).empty()) return {Wish::ToSpeaker};
            const Request go = Go(rest);
            return chat && Failed(go) ? Request{} : go;
        }

        std::string player;
        if (Any(rest, {"everyone", "everybody"})) {
            player = kEveryone;
            std::erase_if(rest, [](const std::string& word) { return word == "everyone" || word == "everybody"; });
        }
        for (std::size_t i = 1; i + 1 < rest.size() && player.empty(); ++i) {
            if (rest[i] != "for" && rest[i] != "on" && rest[i] != "to" && rest[i] != "at") continue;
            player = Player(List(rest.begin() + static_cast<std::ptrdiff_t>(i) + 1, rest.end()), 0.3f);
            if (!player.empty()) rest.resize(i);
        }
        if (player.empty() && kGiveWords.contains(action) && rest.size() > 1) {
            std::size_t end = 0;
            const std::string given = Player({rest[0]}, 0.3f);
            while (!given.empty() && end < rest.size() && Named(given, rest[end])) ++end;
            if (end > 0 && end < rest.size()) {
                player = given;
                rest.erase(rest.begin(), rest.begin() + static_cast<std::ptrdiff_t>(end));
            }
        }

        const bool asks = !action.empty();
        Request order = Order(rest, asks || memory.waiting == Wish::Item);
        order.player = player;
        if (chat && (Failed(order) || !asks || (order.wish == Wish::RandomItem && action != "spawn" && action != "summon"))) return {};
        if (order.wish == Wish::Confused && asks) order.wish = Wish::AskItem;
        if (order.wish == Wish::UnknownItem && !asks) order.wish = level == Level::Named ? Wish::Confused : Wish::None;
        return order;
    }

    std::vector<Request> Brain::Parse(const std::string& heard, const Memory& memory, double now) const {
        List said = Split(heard);
        std::erase(said, "[unk]");
        const bool asksForItem = AnyOf(said, kSpawnWords);
        const bool hasDildo = std::any_of(Items().begin(), Items().end(), [](const auto& item) {
            return std::any_of(item.names.begin(), item.names.end(), [](const List& alias) { return Join(alias) == "dildo"; });
        });
        if (asksForItem && hasDildo) {
            for (std::size_t i = 0; i + 1 < said.size(); ++i) {
                if (said[i] != "bill" || said[i + 1] != "dough") continue;
                said[i] = "dildo";
                said.erase(said.begin() + static_cast<std::ptrdiff_t>(i + 1));
                break;
            }
        }
        for (std::size_t i = 0; i + 1 < said.size(); ++i) {
            if (said[i] != "t" || said[i + 1] != "p") continue;
            said[i] = "tp";
            said.erase(said.begin() + static_cast<std::ptrdiff_t>(i) + 1);
        }
        for (std::size_t i = 0; i + 1 < said.size(); ++i) {
            if (said[i] == "give" && said[i + 1] == "away") {
                said[i] = "giveaway";
                said.erase(said.begin() + static_cast<std::ptrdiff_t>(i) + 1);
            } else if (i > 0 && said[i] == "and" && said[i - 1] == "hundred" && (kTens.contains(said[i + 1]) || std::find(std::begin(kNumbers), std::end(kNumbers), said[i + 1]) != std::end(kNumbers))) {
                said.erase(said.begin() + static_cast<std::ptrdiff_t>(i));
            }
        }
        for (std::size_t i = 0; i + 1 < said.size(); ++i) {
            if (said[i] != "and" || said[i + 1] != "one") continue;
            const bool endsBundle = std::all_of(said.begin() + static_cast<std::ptrdiff_t>(i + 2), said.end(), [](const std::string& word) {
                return word == "spot" || word == "position" || word == "place" || word == "please" || word == "now" || word == "thanks" || word == "thank";
            });
            if (endsBundle) said[i] = "in";
        }
        for (std::size_t i = 0; i < said.size(); ++i) {
            if (const auto same = kSame.find(said[i]); same != kSame.end()) said[i] = same->second;
            if (said[i] == "have" && i > 0 && said[i - 1] != "you") said[i] = "get";
        }

        std::size_t name = said.size();
        std::size_t after = said.size();
        const bool named = Called(said, name, after);
        const Level level = named ? Level::Named : now < memory.awakeUntil ? Level::Awake : Level::Chat;
        List rest(said.begin(), said.begin() + static_cast<std::ptrdiff_t>(name));
        rest.insert(rest.end(), said.begin() + static_cast<std::ptrdiff_t>(after), said.end());
        if (MentionsRival(rest)) {
            const auto verb = std::find_if(rest.begin(), rest.end(), [](const std::string& word) { return kSpawnWords.contains(word) || kGoWords.contains(word); });
            const bool gift = verb != rest.end() && verb + 2 < rest.end() && kGiveWords.contains(*verb) && MentionsRival({verb[1], verb[2]});
            if ((verb == rest.end() || gift) && Player({"blue", "star"}, 0.6f).empty()) {
                if (Any(rest, {"sorry", "friends", "friend", "nice", "peace"})) return {{Wish::Truce, named ? "" : kOverheard}};
                return {{Wish::Beef, named ? "" : kOverheard}};
            }
        }
        if (level == Level::Chat && now >= memory.chatUntil) return {};
        if (named) {
            List before(said.begin(), said.begin() + static_cast<std::ptrdiff_t>(name));
            List tail(said.begin() + static_cast<std::ptrdiff_t>(after), said.end());
            std::erase_if(before, [](const std::string& word) { return word == "hey" || word == "okay"; });
            const bool empty = std::all_of(tail.begin(), tail.end(), [](const std::string& word) { return word == "please" || word == "now" || word == "the" || word == "a"; });
            said = empty ? std::move(before) : std::move(tail);
        }
        if (said.empty()) return named ? std::vector<Request>{{Wish::Listen}} : std::vector<Request>{};

        if (std::vector<Request> switches = Switches(said, level); !switches.empty()) return switches;

        const bool verb = AnyOf(said, kSpawnWords) || AnyOf(said, kGoWords);
        if (now < memory.guessUntil && !verb) {
            if (AnyOf(said, kYesWords) || said == List{"please"} || said == List{"okay"}) return {memory.guess};
            if (AnyOf(said, kNoWords)) return {{Wish::Okay}};
        }
        if (memory.waiting == Wish::ToPlayer && level != Level::Chat && !verb) {
            const Request go = Go(said);
            if (!Failed(go)) return {go};
        }
        if (level != Level::Chat) {
            Request question = Question(said);
            if (question.wish != Wish::None) return {std::move(question)};
        } else if (verb && AskedImpossible(said)) {
            return {{Wish::Impossible}};
        } else if (Any(said, {"thanks", "thank"})) {
            return {{Wish::Thanks}};
        }

        std::vector<List> clauses(1);
        for (const std::string& word : said) {
            if (word != "and" && word != "then" && word != "also" && word != "plus") {
                clauses.back().push_back(word);
                continue;
            }
            const bool open = std::all_of(clauses.back().begin(), clauses.back().end(), [](const std::string& part) { return Modifies(part) || kFiller.contains(part) || kSpawnWords.contains(part); });
            if (!open) clauses.emplace_back();
        }
        std::vector<Request> requests;
        Memory running = memory;
        std::string action;
        for (List& clause : clauses) {
            if (clause.empty() || requests.size() >= 4) continue;
            Request request = Clause(clause, action, level, running);
            for (const std::string& word : clause) {
                if (!kSpawnWords.contains(word) && !kGoWords.contains(word)) continue;
                action = word;
                break;
            }
            if (request.wish == Wish::None) continue;
            if (request.wish == Wish::Item || request.wish == Wish::RandomItem) running.last = request;
            requests.push_back(std::move(request));
        }
        const bool any = std::any_of(requests.begin(), requests.end(), [](const Request& request) { return !Failed(request); });
        if (any) std::erase_if(requests, [](const Request& request) { return Failed(request) && request.wish != Wish::UnknownItem; });
        else if (requests.size() > 1) requests.resize(1);
        if (requests.empty() && named) requests.push_back({Wish::Confused});
        if (!any && named && !mods.empty()) {
            List whole;
            for (const std::string& word : said) if (!kModFiller.contains(word) && !kPressWords.contains(word)) whole.push_back(Single(word));
            if (const Control* mod = whole.empty() ? nullptr : Match(whole, kNear)) return {{Wish::Switch, mod->name, kFlip}};
        }
        return requests;
    }

    std::vector<Request> Brain::Hear(const List& versions, Memory& memory, double now, std::size_t* used) const {
        constexpr double kAwake = 10.0;
        constexpr double kChat = 14.0;
        std::vector<Request> chosen;
        for (std::size_t i = 0; i < versions.size(); ++i) {
            std::vector<Request> requests = Parse(versions[i], memory, now);
            if (requests.empty()) continue;
            const bool clear = std::none_of(requests.begin(), requests.end(), Failed);
            if (clear || chosen.empty()) {
                chosen = std::move(requests);
                if (used) *used = i;
            }
            if (clear) break;
        }
        if (chosen.empty() || chosen.front().target == kOverheard) return chosen;

        memory.awakeUntil = 0.0;
        memory.guessUntil = 0.0;
        memory.waiting = Wish::None;
        memory.chatUntil = now + kChat;
        for (const Request& request : chosen) {
            switch (request.wish) {
                case Wish::Item: case Wish::RandomItem:
                    memory.last = request;
                    break;
                case Wish::Maybe: case Wish::Have: case Wish::Burger:
                    memory.guess = request;
                    memory.guess.wish = Wish::Item;
                    if (request.wish == Wish::Burger) memory.guess.target = "item_pizza";
                    memory.guessUntil = memory.awakeUntil = now + kAwake;
                    break;
                case Wish::AskItem: case Wish::AskPlayer:
                    memory.waiting = request.wish == Wish::AskItem ? Wish::Item : Wish::ToPlayer;
                    memory.awakeUntil = now + kAwake;
                    break;
                case Wish::Listen: case Wish::Confused: case Wish::UnknownItem: case Wish::UnknownPlayer: case Wish::UnknownMod:
                    memory.awakeUntil = now + kAwake;
                    break;
                case Wish::Quiet: case Wish::Bye:
                    memory.chatUntil = 0.0;
                    break;
                default: break;
            }
        }
        return chosen;
    }
}
