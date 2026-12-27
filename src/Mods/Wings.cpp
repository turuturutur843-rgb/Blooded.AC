#include "Wings.hpp"
#include "BotBrain.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Data.hpp"
#include "Drive.hpp"
#include "Frozen.hpp"
#include "Game.hpp"
#include "ItemMods.hpp"
#include "Prefabs.hpp"
#include "SpawnGuard.hpp"
#include "SpawnPace.hpp"
#include "WingShape.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <exception>
#include <string>

namespace BloodedVR::Wings {
    using namespace Game;

    namespace {
        constexpr const char* kTitle = "Item Wings";
        constexpr int kChecksPerTick = 4;
        constexpr double kSettled = 0.7;
        constexpr double kRetry = 3.0;
        constexpr double kStolenTime = 3.0;

        enum class Phase { Off, Open, Closing };

        using Wish = std::array<int, 5>;

        struct Slot {
            Ref<::Component> object;
            Ref<::Rigidbody> body;
            ItemShape shape;
            double stolen = 0.0;
            double nextClaim = 0.0;
            int index = 0;
            bool left = false;
            bool filled = false;
            bool mine = false;
        };

        std::deque<Slot> slots;
        std::deque<double> replaced;
        Phase phase = Phase::Off;
        Wish built{};
        Wish wished{};
        Flap flap;
        Vector3 forward;
        Mod* mod = nullptr;
        bool reopen = false;
        std::size_t cursor = 0;
        double wishedAt = 0.0;
        double nextSpawn = 0.0;
        double nextClean = 0.0;
        double deadline = 0.0;

        std::string ItemId() {
            constexpr const char* items[] = {"item_glowstick", "item_stick_bone", "item_plank", "item_metal_rod", "item_umbrella"};
            const int picked = Options::wingItem.Int();
            return picked < 5 ? items[picked] : Data::items[static_cast<std::size_t>(Options::item.Int())];
        }

        Wish Wanted() {
            const bool own = Options::wingItem.Int() == 5;
            return {Options::wingItem.Int(), own ? Options::item.Int() : 0, Options::wingFeathers.Int(), Options::wingSize.Int(), Options::wingColour.Int()};
        }

        void Release(Slot& slot) {
            slot.object.Set(nullptr);
            slot.body.Set(nullptr);
            slot.stolen = 0.0;
            slot.nextClaim = 0.0;
            slot.filled = false;
            slot.mine = false;
        }

        void Forget() {
            for (Slot& slot : slots) Release(slot);
            slots.clear();
            replaced.clear();
        }

        void TurnOff(const std::string& why) {
            Runtime::Notify(kTitle, why);
            if (mod) Runtime::SetEnabled(*mod, false, false);
        }

        void Open() {
            Forget();
            built = wished = Wanted();
            const int count = Options::wingFeathers.Int();
            for (int i = 0; i < count; ++i) {
                for (const bool left : {true, false}) {
                    Slot& slot = slots.emplace_back();
                    slot.index = i;
                    slot.left = left;
                }
            }
            forward = Vector3(0.0f, 0.0f, 0.0f);
            cursor = 0;
            nextSpawn = 0.0;
            reopen = false;
            phase = Phase::Open;
        }

        void Close(bool again) {
            if (phase == Phase::Off) return;
            reopen = again;
            phase = Phase::Closing;
            nextClean = 0.0;
            deadline = Runtime::Now() + 5.0;
        }

        Back Behind(float delta) {
            const auto flat = [](Vector3 way) {
                way.y = 0.0f;
                return way.sqrMagnitude() > 0.0001f ? Vector3::Normalize(way) : Vector3(0.0f, 0.0f, 0.0f);
            };
            ::Transform* body = player->Body()->GetTransform();
            Vector3 wanted = flat(body->GetForward());
            if (wanted.sqrMagnitude() < 0.5f) wanted = flat(player->Head()->GetForward());
            if (wanted.sqrMagnitude() < 0.5f) wanted = Vector3(0.0f, 0.0f, 1.0f);
            if (forward.sqrMagnitude() < 0.5f) forward = wanted;
            const Vector3 blended = flat(forward + (wanted - forward) * std::min(delta * 14.0f, 1.0f));
            forward = blended.sqrMagnitude() > 0.5f ? blended : wanted;
            const float scale = player->Scale();
            return {body->GetPosition() + player->Rigid()->GetVelocity() * delta, forward, std::isfinite(scale) && scale > 0.05f ? scale : 1.0f};
        }

        std::pair<int, int> Colour(const Slot& slot) {
            const float share = static_cast<float>(slot.index) / static_cast<float>(std::max(built[2] - 1, 1));
            switch (Options::wingColour.Int()) {
                case 1: return {static_cast<int>(share * 230.0f), 127};
                case 2: return {150, 127};
                case 3: return {225, 127};
                case 4: return {32, 127};
                case 5: return {0, 127};
                case 6: return {Options::itemHue.Int(), Options::itemSaturation.Int() * 127 / 100};
                default: return {0, 0};
            }
        }

        void Check(Slot& slot) {
            ::Component* object = slot.object.Get();
            const double now = Runtime::Now();
            NoColliders(object);
            slot.mine = Prefabs::Mine(object);
            if (slot.mine) {
                slot.stolen = 0.0;
                StopFalling(object);
                return;
            }
            if (slot.stolen == 0.0) slot.stolen = now;
            if (now >= slot.nextClaim) {
                slot.nextClaim = now + 0.2;
                Prefabs::Reclaim(object);
            }
            if (now - slot.stolen < kStolenTime) return;
            Release(slot);
            replaced.push_back(now);
        }

        bool Fill(Slot& slot, const Back& back) {
            const Feather place = Place(slot.index, built[2], slot.left, flap.Now(), Options::wingSpan.Float(), 0.3f);
            const auto [hue, strength] = Colour(slot);
            ::Component* object = ItemMods::SpawnStyled(ItemId(), back.Point(place.position), Quaternion(), hue, strength, static_cast<float>(built[3]) / 100.0f);
            if (!object) return false;
            slot.object.Set(object);
            slot.shape = Measure(object);
            auto* body = reinterpret_cast<::Rigidbody*>(object->GetComponentInChildren(::Rigidbody::GetType(), true));
            if (body && body->Alive()) slot.body.Set(body);
            slot.filled = true;
            Check(slot);
            return true;
        }

        void Move(Slot& slot, const Back& back) {
            ::Component* object = slot.object.Get();
            ::Rigidbody* body = slot.body.Get();
            if (!object || !body || !slot.mine) return;
            const float length = LengthNow(object, slot.shape) / back.scale;
            const Feather place = Place(slot.index, built[2], slot.left, flap.Now(), Options::wingSpan.Float(), length);
            Steer(body, back.Point(place.position), Turn(slot.shape.axis, back.Way(place.direction)));
        }

        void Run() {
            const double now = Runtime::Now();
            const float delta = DeltaTime();
            if (!NetPlayer::Local()) {
                for (Slot& slot : slots) Release(slot);
                nextSpawn = now + 1.0;
                return;
            }
            const std::string id = ItemId();
            if (BotBrain::Harmful(id)) return TurnOff("That item is not safe to wear, pick another one");
            if (SpawnGuard::Blocked(id)) return TurnOff("That item closed the game before, pick another one");
            const Wish wish = Wanted();
            if (wish != wished) {
                wished = wish;
                wishedAt = now;
            }
            if (wished != built && now - wishedAt >= kSettled) return Close(true);

            flap.Step(player->Rigid()->GetVelocity(), Options::wingFlap.Float(), delta);
            const Back back = Behind(delta);
            while (!replaced.empty() && now - replaced.front() > 60.0) replaced.pop_front();
            if (replaced.size() > slots.size() * 2) return TurnOff("The game keeps taking the items away");
            if (now >= nextSpawn && SpawnPace::Ready()) {
                const auto empty = std::find_if(slots.begin(), slots.end(), [](const Slot& slot) { return !slot.filled; });
                nextSpawn = now + 0.06;
                if (empty != slots.end() && !Fill(*empty, back)) nextSpawn = now + kRetry;
            }
            for (int i = 0; i < kChecksPerTick && !slots.empty(); ++i) {
                cursor = (cursor + 1) % slots.size();
                Slot& slot = slots[cursor];
                if (!slot.filled) continue;
                if (slot.object.Get()) {
                    Check(slot);
                } else {
                    Release(slot);
                    replaced.push_back(now);
                }
            }
            for (Slot& slot : slots) Move(slot, back);
        }

        void Clean() {
            const double now = Runtime::Now();
            if (now < nextClean) return;
            nextClean = now + 0.25;
            int left = 0;
            for (Slot& slot : slots) {
                ::Component* object = slot.object.Get();
                if (!object) continue;
                if (Prefabs::Mine(object)) {
                    Prefabs::Remove(object);
                    Release(slot);
                } else {
                    Prefabs::Reclaim(object);
                    ++left;
                }
            }
            if (left > 0 && now < deadline) return;
            Forget();
            phase = Phase::Off;
            if (left > 0) Runtime::Notify(kTitle, std::to_string(left) + " items are held by others, use Delete All Prefabs");
            if (reopen || (mod && mod->enabled.load())) Open();
        }
    }

    void Tick() {
        if (phase == Phase::Off) return;
        try {
            if (phase == Phase::Open) Run();
            else Clean();
        } catch (const std::exception& error) {
            Forget();
            phase = Phase::Off;
            TurnOff(error.what());
        }
    }

    void Register() {
        mod = &Registry::AddToggle(Category::kFun, kTitle, "Big wings of items on your back that flap when you move, everyone can see them", {},
                                   [] {
                                       if (phase == Phase::Off) Open();
                                   },
                                   [] { Close(false); });
        mod->supported = [] { return ItemMods::CanSpawn() && ItemMods::CanEdit() && Prefabs::CanDelete(); };
    }
}
