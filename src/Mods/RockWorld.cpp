#include "RockWorld.hpp"

#include <algorithm>
#include <limits>
#include <optional>
#include <utility>

namespace BloodedVR::Rock {
    using namespace Game;

    namespace {
        using BNM::Structures::Mono::Array;
        using BNM::Structures::Mono::List;

        constexpr float kReach = 30.0f;
        constexpr std::uint8_t kPlayerMadeIt = 0;
        constexpr std::uint8_t kEveryBlock = 1;
        constexpr std::uint64_t kAllSides = std::numeric_limits<std::uint64_t>::max();

        struct Voxel {
            int x;
            int y;
            int z;
        };

        struct Bounds {
            Vector3 centre;
            Vector3 extents;
        };

        BNM::Class Type(const char* name) { return BNM::Class("AnimalCompany.Voxel", name, BNM::Image("AnimalCompany.dll")); }

        BNM::Class Chunk() {
            static BNM::Class type = Type("VoxelChunkView");
            return type;
        }

        BNM::Class Group() {
            static BNM::Class type = Type("VoxelChunkGroup");
            return type;
        }

        BNM::Class Sync() {
            static BNM::Class type = Type("VoxelGroupNetSync");
            return type;
        }

        BNM::Class Manager() {
            static BNM::Class type = Type("VoxelManager");
            return type;
        }

        BNM::Class Asteroid() {
            static BNM::Class type = Type("VoxelChunkGroupImposter");
            return type;
        }

        BNM::Method<Bounds>& SizeOf() {
            static BNM::Method<Bounds> method = ::Collider::GetClass().GetMethod("get_bounds", 0);
            return method;
        }

        BNM::Method<Vector3>& ToWorld() {
            static BNM::Method<Vector3> method = Chunk().GetMethod("VoxelToWorld", 1);
            return method;
        }

        BNM::Method<bool>& IsSolid() {
            static BNM::Method<bool> method = Chunk().GetMethod("IsVoxelSolid", 1);
            return method;
        }

        BNM::Method<bool>& SetSolid() {
            static BNM::Method<bool> method = Chunk().GetMethod("SetVoxelSilent", 2);
            return method;
        }

        BNM::Method<void>& Flush() {
            static BNM::Method<void> method = Chunk().GetMethod("FlushChanges", 2);
            return method;
        }

        BNM::Method<void>& Prepare() {
            static BNM::Method<void> method = Chunk().GetMethod("EnsureInitialized", 0);
            return method;
        }

        BNM::Method<void>& Invalidate() {
            static BNM::Method<void> method = Chunk().GetMethod("InvalidateMesh", 0);
            return method;
        }

        BNM::Method<::Component*>& GroupOf() {
            static BNM::Method<::Component*> method = Chunk().GetMethod("get_group", 0);
            return method;
        }

        BNM::Field<bool>& Immune() {
            static BNM::Field<bool> field = Chunk().GetField("immune");
            return field;
        }

        BNM::Field<int>& Number() {
            static BNM::Field<int> field = Chunk().GetField("groupChunkIndex");
            return field;
        }

        BNM::Method<Array<::Component*>*>& ChunksOf() {
            static BNM::Method<Array<::Component*>*> method = Group().GetMethod("get_chunks", 0);
            return method;
        }

        BNM::Method<::Component*>& SyncOf() {
            static BNM::Method<::Component*> method = Group().GetMethod("get_netSync", 0);
            return method;
        }

        BNM::Method<bool>& InSpace() {
            static BNM::Method<bool> method = Group().GetMethod("get_isSector", 0);
            return method;
        }

        BNM::Method<bool>& Synced() {
            static BNM::Method<bool> method = Sync().GetMethod("get_isSyncedWithAuthority", 0);
            return method;
        }

        BNM::Field<Array<List<std::int16_t>*>*>& Waiting() {
            static BNM::Field<Array<List<std::int16_t>*>*> field = Sync().GetField("_pendingDeltas");
            return field;
        }

        BNM::Method<Il2CppObject*>& Current() {
            static BNM::Method<Il2CppObject*> method = Manager().GetMethod("get_instanceIfExists", 0);
            return method;
        }

        BNM::Method<void>& Redraw() {
            static BNM::Method<void> method = Manager().GetMethod("RequestMeshUpdate", 1);
            return method;
        }

        BNM::Method<void>& RedrawAround() {
            static BNM::Method<void> method = Manager().GetMethod("InvalidateNeighborMeshes", 2);
            return method;
        }

        BNM::Field<std::uint8_t>& Mode() {
            static BNM::Field<std::uint8_t> field = Manager().GetField("networkMode");
            return field;
        }

        struct SendEveryBlock {
            std::uint8_t before = Mode().Get();

            SendEveryBlock() { Mode().Set(kEveryBlock); }
            ~SendEveryBlock() { Mode().Set(before); }
            SendEveryBlock(const SendEveryBlock&) = delete;
            SendEveryBlock& operator=(const SendEveryBlock&) = delete;
        };

        ::Component* Touched(const RaycastHit& hit) {
            auto* collider = static_cast<::Component*>(hit.GetCollider());
            if (!collider || !collider->Alive()) return nullptr;
            ::Component* chunk = collider->GetComponent(Chunk().GetMonoType());
            if (chunk && chunk->Alive()) return chunk;
            ::Component* asteroid = collider->GetComponentInParent(Asteroid().GetMonoType(), true);
            chunk = asteroid && asteroid->Alive() ? asteroid->GetComponentInChildren(Chunk().GetMonoType(), true) : nullptr;
            return chunk && chunk->Alive() ? chunk : nullptr;
        }

        std::vector<Cell> HardPart(::Component* chunk, const Grid& grid, const Frame& frame) {
            ::Component* asteroid = chunk->GetComponentInParent(Asteroid().GetMonoType(), true);
            ::GameObject* holder = asteroid && asteroid->Alive() ? asteroid->GetGameObject() : nullptr;
            auto* colliders = holder ? holder->GetComponentsInChildren(::Collider::GetType()) : nullptr;
            if (!colliders) return {};
            std::vector<Cell> most;
            for (::Component* collider : colliders->ToVector()) {
                if (!collider || !collider->Alive()) continue;
                ::Component* rock = collider->GetComponent(Chunk().GetMonoType());
                if (rock && rock->Alive()) continue;
                const Bounds bounds = SizeOf()[collider]();
                std::vector<Cell> cells = Filled(grid, frame, bounds.centre, bounds.extents);
                if (cells.size() > most.size()) most = std::move(cells);
            }
            return most;
        }

        Frame Measure(::Component* chunk) {
            const Vector3 origin = ToWorld()[chunk](Voxel{0, 0, 0});
            return {origin, {ToWorld()[chunk](Voxel{1, 0, 0}) - origin, ToWorld()[chunk](Voxel{0, 1, 0}) - origin, ToWorld()[chunk](Voxel{0, 0, 1}) - origin}};
        }

        bool AtBorder(const Cell& voxel) {
            const auto near = [](int along) { return along <= 1 || along >= Grid::kChunk - 2; };
            return near(voxel.x) || near(voxel.y) || near(voxel.z);
        }
    }

    bool World::Supported() {
        return ToWorld().IsValid() && IsSolid().IsValid() && SetSolid().IsValid() && Flush().IsValid() && Prepare().IsValid() && Invalidate().IsValid() && GroupOf().IsValid() &&
               Immune().IsValid() && Number().IsValid() && ChunksOf().IsValid() && SyncOf().IsValid() && InSpace().IsValid() && Synced().IsValid() && Waiting().IsValid() &&
               Current().IsValid() && Redraw().IsValid() && RedrawAround().IsValid() && Mode().IsValid() && Asteroid().IsValid() && SizeOf().IsValid();
    }

    std::shared_ptr<World> World::Find(const RaycastHit& hit) {
        ::Component* touched = Touched(hit);
        ::Component* owner = touched ? GroupOf()[touched]() : nullptr;
        if (!owner || !owner->Alive()) return nullptr;
        const Frame first = Measure(touched);
        std::vector<::Component*> chunks{touched};
        std::vector<std::optional<Cell>> places{Cell{}};
        const Array<::Component*>* all = ChunksOf()[owner]();
        for (std::size_t i = 0; all && i < all->GetCapacity(); ++i) {
            ::Component* chunk = all->GetData()[i];
            if (!chunk || chunk == touched || !chunk->Alive()) continue;
            chunks.push_back(chunk);
            places.push_back(first.Piece(Measure(chunk)));
        }
        auto world = std::make_shared<World>();
        std::vector<Cell> joined;
        for (const int index : Connected(places, 0)) {
            joined.push_back(*places[index]);
            world->pieces.emplace_back().Set(chunks[index]);
            Prepare()[chunks[index]]();
        }
        world->group.Set(owner);
        world->grid = Grid(joined);
        world->frame = first;
        world->frame.origin = first.At(world->grid.First());
        world->floating = InSpace()[owner]();
        if (world->floating) world->core = HardPart(touched, world->grid, world->frame);
        return world;
    }

    bool World::Holds(const RaycastHit& hit) const {
        const ::Component* touched = Touched(hit);
        return touched && std::any_of(pieces.begin(), pieces.end(), [&](const Ref<::Component>& piece) { return piece.Get() == touched; });
    }

    State World::Check() {
        ::Component* owner = group.Get();
        if (!owner) return State::Gone;
        bool locked = false;
        for (const Ref<::Component>& piece : pieces) {
            ::Component* chunk = piece.Get();
            if (!chunk) return State::Gone;
            locked |= Immune()[static_cast<void*>(chunk)].Get();
        }
        ::Component* sync = SyncOf()[owner]();
        if (locked || !sync || !sync->Alive()) return State::Locked;
        if (!Synced()[sync]()) return State::Loading;
        const Vector3 head = player->Head()->GetPosition();
        const Cell size = grid.Size();
        const Cell near = frame.Near(head);
        const Cell closest{std::clamp(near.x, 0, size.x - 1), std::clamp(near.y, 0, size.y - 1), std::clamp(near.z, 0, size.z - 1)};
        return Vector3::Distance(head, frame.At(closest)) > kReach ? State::Far : State::Ready;
    }

    std::vector<std::uint8_t> World::Read() const {
        std::vector<std::uint8_t> rock(grid.Count(), kKeep);
        for (int piece = 0; piece < static_cast<int>(pieces.size()); ++piece) {
            ::Component* chunk = pieces[piece].Get();
            if (!chunk) continue;
            for (int voxel = 0; voxel < Grid::kChunk * Grid::kChunk * Grid::kChunk; ++voxel) {
                const Cell inside{voxel % Grid::kChunk, voxel / Grid::kChunk % Grid::kChunk, voxel / Grid::kChunk / Grid::kChunk};
                const std::uint8_t now = IsSolid()[chunk](Voxel{inside.x, inside.y, inside.z}) ? kRock : kAir;
                std::uint8_t& known = rock[grid.Index(grid.At(Grid::Copy{piece, inside}))];
                known = known == kKeep || known == now ? now : static_cast<std::uint8_t>(kMixed);
            }
        }
        return rock;
    }

    std::vector<int> World::Space() const {
        std::vector<int> space(pieces.size(), 0);
        ::Component* owner = group.Get();
        ::Component* sync = owner ? SyncOf()[owner]() : nullptr;
        if (!sync || !sync->Alive()) return space;
        const Array<List<std::int16_t>*>* lists = Waiting()[static_cast<void*>(sync)].Get();
        for (std::size_t i = 0; lists && i < pieces.size(); ++i) {
            ::Component* chunk = pieces[i].Get();
            const int number = chunk ? Number()[static_cast<void*>(chunk)].Get() : -1;
            if (number < 0 || number >= static_cast<int>(lists->GetCapacity())) continue;
            const List<std::int16_t>* list = lists->GetData()[number];
            if (list) space[i] = std::max(0, Job::kMostWaiting - list->GetSize());
        }
        return space;
    }

    void World::Apply(const std::vector<Change>& changes) {
        Il2CppObject* manager = Current()();
        if (!manager) return;
        for (int piece = 0; piece < static_cast<int>(pieces.size()); ++piece) {
            ::Component* chunk = pieces[piece].Get();
            if (!chunk) continue;
            bool touched = false;
            bool border = false;
            for (const bool solid : {false, true}) {
                bool changed = false;
                for (const Change& change : changes) {
                    if (change.piece != piece || change.solid != solid) continue;
                    if (!SetSolid()[chunk](Voxel{change.voxel.x, change.voxel.y, change.voxel.z}, solid)) continue;
                    changed = true;
                    border |= AtBorder(change.voxel);
                }
                if (!changed) continue;
                touched = true;
                const SendEveryBlock guard;
                Flush()[chunk](solid, kPlayerMadeIt);
            }
            if (!touched) continue;
            Invalidate()[chunk]();
            Redraw()[manager](chunk);
            if (border) RedrawAround()[manager](chunk, kAllSides);
        }
    }
}
