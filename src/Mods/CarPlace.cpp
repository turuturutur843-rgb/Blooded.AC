#include "CarPlace.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace BloodedVR::CarPlace {
    using Scene::Vector3;

    namespace {
        constexpr float kGood = 0.6f;
        constexpr float kSure = 0.85f;
        constexpr float kFewest = 0.35f;
        constexpr float kBase = 0.35f;
        constexpr float kLoosest = 0.25f;
        constexpr float kTrust = 0.5f;
        constexpr float kMoved = 0.6f;

        struct Guess {
            float yaw = 0.0f;
            float x = 0.0f;
            float z = 0.0f;
            float score = 0.0f;
        };

        float Close(float off, float loose) { return std::max(1.0f - off / (loose * loose), 0.0f); }

        float Square(float value) { return value * value; }

        float TurnedX(const Vector3& at, float sine, float cosine) { return at.x * cosine + at.z * sine; }

        float TurnedZ(const Vector3& at, float sine, float cosine) { return at.z * cosine - at.x * sine; }

        float Match(const Mark& mark, const Guess& guess, float sine, float cosine, float loose) {
            return Close(Square(guess.x + TurnedX(mark.at, sine, cosine) - mark.seen.x) + Square(guess.z + TurnedZ(mark.at, sine, cosine) - mark.seen.z), loose);
        }

        Guess Through(const std::vector<Mark>& marks, const Mark& pivot, float yaw, float loose) {
            const float sine = std::sin(yaw);
            const float cosine = std::cos(yaw);
            Guess guess{yaw, pivot.seen.x - TurnedX(pivot.at, sine, cosine), pivot.seen.z - TurnedZ(pivot.at, sine, cosine), 0.0f};
            for (const Mark& mark : marks) guess.score += Match(mark, guess, sine, cosine, loose);
            return guess;
        }

        float Reach(const std::vector<Mark>& marks) {
            float reach = 0.0f;
            for (const Mark& mark : marks) reach = std::max(reach, std::hypot(mark.at.x - marks.front().at.x, mark.at.z - marks.front().at.z));
            return reach;
        }

        Guess Search(const std::vector<Mark>& marks, float loose, float reach, const std::optional<Spot>& before) {
            const auto count = static_cast<float>(marks.size());
            Guess best;
            const auto keep = [&](const Guess& guess) { if (guess.score > best.score) best = guess; };
            if (before) for (const Mark& mark : marks) keep(Through(marks, mark, before->yaw, loose));
            if (best.score >= kGood * count) return best;
            for (std::size_t i = 0; i < marks.size(); ++i) {
                for (std::size_t j = i + 1; j < marks.size(); ++j) {
                    const Vector3 plan = marks[j].at - marks[i].at;
                    const Vector3 seen = marks[j].seen - marks[i].seen;
                    const float length = std::hypot(plan.x, plan.z);
                    if (length < kBase * reach || std::fabs(std::hypot(seen.x, seen.z) - length) > loose) continue;
                    keep(Through(marks, marks[i], std::atan2(seen.x, seen.z) - std::atan2(plan.x, plan.z), loose));
                    if (best.score >= kSure * count) return best;
                }
            }
            return best;
        }

        void Settle(const std::vector<Mark>& marks, Guess& guess, float loose) {
            const float sine = std::sin(guess.yaw);
            const float cosine = std::cos(guess.yaw);
            float sum = 0.0f;
            Vector3 at(0.0f, 0.0f, 0.0f);
            Vector3 seen(0.0f, 0.0f, 0.0f);
            for (const Mark& mark : marks) {
                const float weight = Match(mark, guess, sine, cosine, loose);
                sum += weight;
                at = at + mark.at * weight;
                seen = seen + mark.seen * weight;
            }
            if (sum <= 0.0f) return;
            at = at * (1.0f / sum);
            seen = seen * (1.0f / sum);
            float along = 0.0f;
            float across = 0.0f;
            float spread = 0.0f;
            for (const Mark& mark : marks) {
                const float weight = Match(mark, guess, sine, cosine, loose);
                const Vector3 from = mark.at - at;
                const Vector3 to = mark.seen - seen;
                along += weight * (from.x * to.x + from.z * to.z);
                across += weight * (from.z * to.x - from.x * to.z);
                spread += weight * (from.x * from.x + from.z * from.z);
            }
            if (spread > loose * loose * sum) guess.yaw = std::atan2(across, along);
            guess.x = seen.x - TurnedX(at, std::sin(guess.yaw), std::cos(guess.yaw));
            guess.z = seen.z - TurnedZ(at, std::sin(guess.yaw), std::cos(guess.yaw));
        }

        float Level(const std::vector<const Mark*>& marks, float loose, float aside, const std::optional<Spot>& before) {
            const std::array<float, 3> moves{0.0f, aside, -aside};
            const float trust = kTrust * static_cast<float>(marks.size());
            const auto fit = [&](const Mark& mark, float level, float& off) {
                float best = 0.0f;
                for (const float move : moves) {
                    if (mark.steady && move != 0.0f) continue;
                    const float away = mark.seen.y - mark.at.y - move - level;
                    const float close = Close(away * away, loose) * (move == 0.0f ? 1.0f : kMoved);
                    if (close <= best) continue;
                    best = close;
                    off = away;
                }
                return best;
            };
            float level = 0.0f;
            float most = -1.0f;
            for (const Mark* mark : marks) {
                for (const float move : moves) {
                    if (mark->steady && move != 0.0f) continue;
                    const float wanted = mark->seen.y - mark->at.y - move;
                    float score = before ? trust * std::max(1.0f - std::fabs(wanted - before->position.y) / aside, 0.0f) : 0.0f;
                    float off = 0.0f;
                    for (const Mark* other : marks) score += fit(*other, wanted, off) * (other->steady ? trust : 1.0f);
                    if (score <= most) continue;
                    most = score;
                    level = wanted;
                }
            }
            float sum = 0.0f;
            float shift = 0.0f;
            for (const Mark* mark : marks) {
                float off = 0.0f;
                const float weight = fit(*mark, level, off);
                sum += weight;
                shift += weight * off;
            }
            return sum > 0.0f ? level + shift / sum : level;
        }
    }

    float Heading(const Scene::Quaternion& rotation) {
        const Vector3 ahead = Scene::Turn(rotation, {0, 0, 1});
        const Vector3 up = Scene::Turn(rotation, {0, 1, 0});
        const Vector3 way = std::fabs(ahead.y) < 0.9f ? ahead : up * (ahead.y > 0.0f ? -1.0f : 1.0f);
        return std::atan2(way.x, way.z);
    }

    std::optional<Spot> Find(const std::vector<Mark>& marks, float loose, float aside, const std::optional<Spot>& before) {
        if (marks.size() < 2) return std::nullopt;
        const float reach = Reach(marks);
        loose = std::min(loose, std::max(kLoosest * reach, 0.05f));
        Guess guess = Search(marks, loose, reach, before);
        for (const float share : {1.0f, 0.5f, 0.5f}) Settle(marks, guess, loose * share);
        const float sine = std::sin(guess.yaw);
        const float cosine = std::cos(guess.yaw);
        std::vector<const Mark*> agreed;
        for (const Mark& mark : marks) if (Match(mark, guess, sine, cosine, loose) > 0.0f) agreed.push_back(&mark);
        if (agreed.size() < 2 || static_cast<float>(agreed.size()) < kFewest * static_cast<float>(marks.size())) return std::nullopt;
        return Spot{{guess.x, Level(agreed, loose, aside, before), guess.z}, guess.yaw};
    }
}
