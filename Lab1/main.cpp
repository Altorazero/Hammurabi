#include "game.h"

#include <fstream>
#include <iostream>
#include <limits>
#include <optional>
#include <string>
#define NOMINMAX
#include <windows.h>
namespace {

    std::optional<int> read_integer(const std::string& prompt) {
        for (;;) {
            std::cout << prompt;
            int value = 0;
            if (std::cin >> value) return value;
            if (std::cin.eof()) return std::nullopt;
            std::cout << "Введите целое число.\n";
            std::cin.clear();
            std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
        }
    }

    bool ask_yes_no(const std::string& prompt) {
        for (;;) {
            std::cout << prompt << " (д/н): ";
            std::string answer;
            if (!(std::cin >> answer)) return false;
            if (answer == "д" || answer == "Д" || answer == "y" || answer == "Y")
                return true;
            if (answer == "н" || answer == "Н" || answer == "n" || answer == "N")
                return false;
            std::cout << "Ответьте «д» или «н».\n";
        }
    }

    void print_state(const hammurabi::GameEngine& game) {
        const auto& state = game.state();
        std::cout << "\nРаунд " << state.round << '/' << hammurabi::kGameLength
            << " | жители: " << state.population
            << " | пшеница: " << state.grain
            << " | акры: " << state.acres
            << " | цена акра: " << state.land_price << '\n';
    }

    bool save_game(const hammurabi::GameEngine& game, const std::string& path) {
        std::string error;
        if (!game.save(path, error)) {
            std::cerr << error << '\n';
            return false;
        }
        std::cout << "Игра сохранена в " << path << ".\n";
        return true;
    }

} // namespace

int main(int argc, char* argv[]) {
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
    const std::string save_path = argc > 1 ? argv[1] : "hammurabi.save";
    hammurabi::GameEngine game;
    std::string error;
    std::fstream save_file(save_path, std::ios::in);
    if (save_file.good()) {
        save_file.close();
        if (ask_yes_no("Найдено сохранение. Продолжить игру?")) {
            auto loaded = hammurabi::GameEngine::load(save_path, error);
            if (loaded) {
                game = *loaded;
                std::cout << "Сохранение загружено.\n";
            }
            else {
                std::cout << error << "\nНачинаем новую игру.\n";
            }
        }
        else {
            std::cout << "Начинаем новую игру.\n";
        }
    }

    while (game.status() == hammurabi::GameStatus::running) {
        print_state(game);
        if (ask_yes_no("Выйти и сохранить прогресс?")) {
            save_game(game, save_path);
            return 0;
        }

        hammurabi::Actions actions;
        const auto acres_to_buy = read_integer("Купить акров (0 — нет): ");
        if (!acres_to_buy) return 0;
        actions.acres_to_buy = *acres_to_buy;
        const auto acres_to_sell = read_integer("Продать акров (0 — нет): ");
        if (!acres_to_sell) return 0;
        actions.acres_to_sell = *acres_to_sell;
        const auto grain_to_feed = read_integer("Пшеница на корм жителям: ");
        if (!grain_to_feed) return 0;
        actions.grain_to_feed = *grain_to_feed;
        const auto acres_to_plant = read_integer("Засеять акров: ");
        if (!acres_to_plant) return 0;
        actions.acres_to_plant = *acres_to_plant;

        auto result = game.advance(actions, error);
        if (!result) {
            std::cout << "Предупреждение: " << error << "\n";
            continue;
        }

        std::cout << "Голодало: " << result->people_starved << " ("
            << result->starvation_percent << "%); новых жителей: "
            << result->newcomers << "; погибло от чумы: "
            << result->plague_deaths << ".\n";
        if (result->harvest_per_acre > 0) {
            std::cout << "Урожай: " << result->harvest_per_acre
                << " буш./акр, собрано "
                << result->harvested_grain << ".\n";
        }
        std::cout << "Крысы уничтожили " << result->rat_loss_percent
            << "% пшеницы; оценка раунда: " << result->rating
            << "/100 (" << hammurabi::rating_label(result->rating)
            << ").\n";
    }

    switch (game.status()) {
    case hammurabi::GameStatus::starvation:
        std::cout << "Правление окончено: от голода погибло более 45% жителей.\n";
        break;
    case hammurabi::GameStatus::depopulated:
        std::cout << "Правление окончено: население погибло.\n";
        break;
    case hammurabi::GameStatus::completed:
        std::cout << "Вы пережили все 10 раундов.\n";
        break;
    case hammurabi::GameStatus::running:
        break;
    }
    std::cout << "Итоговая оценка: " << game.final_rating() << "/100 ("
        << hammurabi::rating_label(game.final_rating()) << ").\n";
    return 0;
}