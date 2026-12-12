#include "game.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <limits>
#include <utility>

namespace hammurabi {
    namespace {

        ValidationResult invalid(std::string message) {
            return { false, std::move(message) };
        }

        bool valid_state(const State& state) {
            return state.population >= 0 &&
                std::isfinite(state.grain) &&
                state.grain >= 0.0 &&
                state.acres >= 0 &&
                state.round >= 1 &&
                state.round <= kGameLength + 1 &&
                state.land_price >= kMinimumLandPrice &&
                state.land_price <= kMaximumLandPrice;
        }

        bool valid_status(const State& state, GameStatus status) {
            switch (status) {
            case GameStatus::running:
                return state.population > 0 && state.round <= kGameLength;
            case GameStatus::starvation:
                return state.population > 0 && state.round >= 2;
            case GameStatus::depopulated:
                return state.population == 0 && state.round >= 2;
            case GameStatus::completed:
                return state.population > 0 && state.round == kGameLength + 1;
            }
            return false;
        }

        int draw(std::mt19937& random, int minimum, int maximum) {
            return std::uniform_int_distribution<int>(minimum, maximum)(random);
        }

    } // namespace

    ValidationResult validate_actions(const State& state, const Actions& actions) {
        if (!valid_state(state)) {
            return invalid("Состояние игры повреждено.");
        }
        if (actions.acres_to_buy < 0 || actions.acres_to_sell < 0 ||
            actions.grain_to_feed < 0 || actions.acres_to_plant < 0) {
            return invalid("Все количества должны быть неотрицательными.");
        }
        if (actions.acres_to_buy > 0 && actions.acres_to_sell > 0) {
            return invalid("За один раунд можно только покупать или продавать землю.");
        }
        if (actions.acres_to_sell > state.acres) {
            return invalid("Нельзя продать больше земли, чем у вас есть.");
        }

        const auto purchase_cost =
            static_cast<std::int64_t>(actions.acres_to_buy) * state.land_price;
        if (purchase_cost > state.grain) {
            return invalid("На такую покупку не хватает пшеницы.");
        }
        const auto remaining_acres =
            static_cast<std::int64_t>(state.acres) + actions.acres_to_buy -
            actions.acres_to_sell;
        if (remaining_acres > std::numeric_limits<int>::max()) {
            return invalid("Слишком много земли.");
        }
        if (actions.acres_to_plant > remaining_acres) {
            return invalid("Нельзя засеять больше акров, чем у вас есть после сделки.");
        }

        const auto labor_limit =
            static_cast<std::int64_t>(state.population) * kMaximumAcresPerPerson;
        if (actions.acres_to_plant > labor_limit) {
            return invalid("Нарушено ограничение труда: один житель может обработать не более 10 акров.");
        }

        const auto sale_income =
            static_cast<std::int64_t>(actions.acres_to_sell) * state.land_price;
        const double grain_after_trade =
            state.grain - static_cast<double>(purchase_cost) +
            static_cast<double>(sale_income);
        const double seed_cost = actions.acres_to_plant * kSeedPerAcre;
        if (actions.grain_to_feed + seed_cost > grain_after_trade + 1e-9) {
            return invalid("Не хватает пшеницы на корм и семена.");
        }

        return {};
    }

    int calculate_rating(const State& state) {
        const double land_score = state.population == 0
            ? 0.0
            : std::min(1.0, static_cast<double>(state.acres) /
                (static_cast<double>(kMaximumAcresPerPerson) *
                    state.population));
        const double population_score =
            std::min(1.0, static_cast<double>(state.population) /
                kInitialPopulation);
        return static_cast<int>(std::lround(50.0 * (land_score + population_score)));
    }

    std::string rating_label(int rating) {
        if (rating >= 90) return "превосходно";
        if (rating >= 75) return "хорошо";
        if (rating >= 60) return "удовлетворительно";
        if (rating >= 40) return "плохо";
        return "катастрофически";
    }

    GameEngine::GameEngine(std::uint32_t seed) : random_(seed) {
        state_.land_price = draw(random_, kMinimumLandPrice, kMaximumLandPrice);
    }

    int GameEngine::final_rating() const {
        return calculate_rating(state_);
    }

    ValidationResult GameEngine::validate(const Actions& actions) const {
        if (status_ != GameStatus::running) {
            return invalid("Игра уже завершена.");
        }
        return validate_actions(state_, actions);
    }

    std::optional<RoundResult> GameEngine::advance(const Actions& actions,
        std::string& error) {
        const auto validation = validate(actions);
        if (!validation.valid) {
            error = validation.message;
            return std::nullopt;
        }

        RoundResult result;
        result.round = state_.round;
        state_.acres += actions.acres_to_buy - actions.acres_to_sell;
        state_.grain +=
            static_cast<double>(actions.acres_to_sell - actions.acres_to_buy) *
            state_.land_price;
        state_.grain = std::max(
            0.0, state_.grain - actions.grain_to_feed -
            actions.acres_to_plant * kSeedPerAcre);

        const int population_before_food = state_.population;
        const int people_fed = std::min(
            state_.population, actions.grain_to_feed / kGrainPerPerson);
        result.people_starved = state_.population - people_fed;
        state_.population = people_fed;
        result.starvation_percent = population_before_food == 0
            ? 100
            : static_cast<int>(
                (static_cast<std::int64_t>(result.people_starved) * 100 +
                    population_before_food - 1) /
                population_before_food);
        state_.round++;

        if (state_.population == 0) {
            status_ = GameStatus::depopulated;
        }
        else if (static_cast<std::int64_t>(result.people_starved) * 100 >
            static_cast<std::int64_t>(population_before_food) *
            kMaximumStarvationPercent) {
            status_ = GameStatus::starvation;
        }
        else {
            const int affordable_newcomers = static_cast<int>(std::min(
                state_.grain / kGrainPerPerson,
                static_cast<double>(std::numeric_limits<int>::max())));
            result.newcomers =
                std::min({ state_.population / 10, affordable_newcomers,
                          std::numeric_limits<int>::max() - state_.population });
            state_.population += result.newcomers;

            if (draw(random_, 1, 100) <= kPlagueChancePercent) {
                result.plague_deaths = (state_.population + 1) / 2;
                state_.population -= result.plague_deaths;
            }

            if (actions.acres_to_plant > 0) {
                result.harvest_per_acre = draw(
                    random_, kMinimumHarvestPerAcre, kMaximumHarvestPerAcre);
                result.harvested_grain =
                    static_cast<double>(actions.acres_to_plant) *
                    result.harvest_per_acre;
                state_.grain += result.harvested_grain;
            }

            result.rat_loss_percent =
                draw(random_, 0, kMaximumRatLossPercent);
            result.grain_lost_to_rats =
                state_.grain * result.rat_loss_percent / 100.0;
            state_.grain -= result.grain_lost_to_rats;

            if (state_.round > kGameLength) {
                status_ = GameStatus::completed;
            }
            else {
                state_.land_price =
                    draw(random_, kMinimumLandPrice, kMaximumLandPrice);
            }
        }

        result.rating = calculate_rating(state_);
        result.status = status_;
        error.clear();
        return result;
    }

    bool GameEngine::save(const std::string& path, std::string& error) const {
        std::fstream file(path, std::ios::out | std::ios::trunc);
        if (!file) {
            error = "Не удалось открыть файл сохранения для записи: " + path;
            return false;
        }

        file << "HAMMURABI_SAVE 1\n"
            << state_.population << ' '
            << std::setprecision(std::numeric_limits<double>::max_digits10)
            << state_.grain << ' ' << state_.acres << ' ' << state_.round << ' '
            << state_.land_price << ' '
            << static_cast<int>(status_) << '\n'
            << random_ << '\n';
        if (!file) {
            error = "Не удалось записать файл сохранения: " + path;
            return false;
        }
        error.clear();
        return true;
    }

    std::optional<GameEngine> GameEngine::load(const std::string& path,
        std::string& error) {
        std::fstream file(path, std::ios::in);
        if (!file) {
            error = "Не удалось открыть файл сохранения: " + path;
            return std::nullopt;
        }

        std::string magic;
        int version = 0;
        State state;
        int status_value = 0;
        std::mt19937 random;
        if (!(file >> magic >> version) ||
            magic != "HAMMURABI_SAVE" || version != 1 ||
            !(file >> state.population >> state.grain >> state.acres >>
                state.round >> state.land_price >> status_value >> random)) {
            error = "Файл сохранения повреждён или имеет неизвестный формат.";
            return std::nullopt;
        }
        const auto status = static_cast<GameStatus>(status_value);
        if (!valid_state(state) || !valid_status(state, status) ||
            status_value < static_cast<int>(GameStatus::running) ||
            status_value > static_cast<int>(GameStatus::completed)) {
            error = "Файл сохранения содержит недопустимое состояние.";
            return std::nullopt;
        }

        GameEngine engine(0);
        engine.state_ = state;
        engine.status_ = status;
        engine.random_ = random;
        error.clear();
        return engine;
    }

} // namespace hammurabi