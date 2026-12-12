#pragma once

#include <cstdint>
#include <optional>
#include <random>
#include <string>

namespace hammurabi {

     constexpr int kGameLength = 10;
     constexpr int kInitialPopulation = 100;
     constexpr double kInitialGrain = 2800.0;
     constexpr int kInitialAcres = 1000;
     constexpr int kMinimumLandPrice = 17;
     constexpr int kMaximumLandPrice = 26;
     constexpr int kMinimumHarvestPerAcre = 1;
     constexpr int kMaximumHarvestPerAcre = 6;
     constexpr int kMaximumRatLossPercent = 7;
     constexpr int kGrainPerPerson = 20;
     constexpr int kMaximumAcresPerPerson = 10;
     constexpr double kSeedPerAcre = 0.5;
     constexpr int kPlagueChancePercent = 15;
     constexpr int kMaximumStarvationPercent = 45;

    struct State {
        int population = kInitialPopulation;
        double grain = kInitialGrain;
        int acres = kInitialAcres;
        int round = 1;
        int land_price = kMinimumLandPrice;
    };

    struct Actions {
        int acres_to_buy = 0;
        int acres_to_sell = 0;
        int grain_to_feed = 0;
        int acres_to_plant = 0;
    };

    enum class GameStatus {
        running,
        starvation,
        depopulated,
        completed
    };

    struct RoundResult {
        int round = 0;
        int people_starved = 0;
        int starvation_percent = 0;
        int newcomers = 0;
        int plague_deaths = 0;
        int harvest_per_acre = 0;
        double harvested_grain = 0.0;
        int rat_loss_percent = 0;
        double grain_lost_to_rats = 0.0;
        int rating = 0;
        GameStatus status = GameStatus::running;
    };

    struct ValidationResult {
        bool valid = true;
        std::string message;
    };

    ValidationResult validate_actions(const State& state, const Actions& actions);
    int calculate_rating(const State& state);
    std::string rating_label(int rating);

    class GameEngine {
    public:
        explicit GameEngine(std::uint32_t seed = std::random_device{}());

        const State& state() const noexcept { return state_; }
        GameStatus status() const noexcept { return status_; }
        int final_rating() const;

        ValidationResult validate(const Actions& actions) const;
        std::optional<RoundResult> advance(const Actions& actions,
            std::string& error);

        bool save(const std::string& path, std::string& error) const;
        static std::optional<GameEngine> load(const std::string& path,
            std::string& error);

    private:
        State state_;
        GameStatus status_ = GameStatus::running;
        std::mt19937 random_;
    };

} // namespace hammurabi