/**
 * \file config_parser.hpp
 * \brief Парсер конфигурационного файла в формате TOML
 * \date 2026-02-22
 * \version 1.0.0
 */

#ifndef CSV_MEDIAN_CALCULATOR_CONFIG_PARSER_HPP
#define CSV_MEDIAN_CALCULATOR_CONFIG_PARSER_HPP

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include <toml++/toml.hpp>
#include <spdlog/spdlog.h>

namespace csv_median {

/**
 * \brief Структура конфигурации приложения
 */
struct config {
    std::filesystem::path input_dir;       ///< Директория с входными CSV-файлами
    std::optional<std::filesystem::path> output_dir;  ///< Директория для выходных файлов
    std::vector<std::string> filename_mask;           ///< Маски для фильтрации файлов
};

/**
 * \brief Парсит конфигурационный файл TOML
 * \param config_path Путь к конфигурационному файлу
 * \return Конфигурация приложения или std::nullopt при ошибке
 */
inline std::optional<config> parse_config(const std::filesystem::path& config_path)
{
    spdlog::info("Чтение конфигурации: {}", config_path.string());

    if (!std::filesystem::exists(config_path)) {
        spdlog::error("Конфигурационный файл не найден: {}", config_path.string());
        return std::nullopt;
    }

    toml::table config_table;
    try {
        config_table = toml::parse_file(config_path.string());
    } catch (const toml::parse_error& err) {
        spdlog::error("Ошибка парсинга TOML: {}", err.description());
        return std::nullopt;
    }

    config cfg;

    // Чтение обязательного параметра input
    const auto* main_section = config_table["main"].as_table();
    if (!main_section) {
        spdlog::error("Отсутствует секция [main] в конфигурации");
        return std::nullopt;
    }

    const auto* input_val = main_section->get("input");
    if (!input_val) {
        spdlog::error("Отсутствует обязательный параметр 'input' в конфигурации");
        return std::nullopt;
    }

    const auto input_str = input_val->value<std::string>();
    if (!input_str.has_value()) {
        spdlog::error("Некорректный тип параметра 'input' (ожидается строка)");
        return std::nullopt;
    }

    cfg.input_dir = std::filesystem::path(input_str.value());

    // Валидация входной директории
    if (!std::filesystem::exists(cfg.input_dir)) {
        spdlog::error("Входная директория не существует: {}", cfg.input_dir.string());
        return std::nullopt;
    }

    if (!std::filesystem::is_directory(cfg.input_dir)) {
        spdlog::error("Путь input не является директорией: {}", cfg.input_dir.string());
        return std::nullopt;
    }

    // Чтение опционального параметра output
    const auto* output_val = main_section->get("output");
    if (output_val) {
        const auto output_str = output_val->value<std::string>();
        if (output_str.has_value()) {
            cfg.output_dir = std::filesystem::path(output_str.value());
        } else {
            spdlog::warn("Некорректный тип параметра 'output', будет использовано значение по умолчанию");
        }
    }

    // Чтение опционального параметра filename_mask
    const auto* mask_val = main_section->get("filename_mask");
    if (mask_val) {
        const auto* mask_arr = mask_val->as_array();
        if (mask_arr) {
            for (const auto& elem : *mask_arr) {
                const auto str_val = elem.value<std::string>();
                if (str_val.has_value()) {
                    cfg.filename_mask.push_back(str_val.value());
                }
            }
        }
    }

    spdlog::info("Входная директория: {}", cfg.input_dir.string());
    spdlog::info(
        "Выходная директория: {}",
        cfg.output_dir.has_value() ? cfg.output_dir->string() : "<по умолчанию>"
    );
    spdlog::info(
        "Маски файлов: {}",
        cfg.filename_mask.empty() ? "<все файлы>" : [&cfg]() -> std::string {
            std::string result;
            for (const auto& mask : cfg.filename_mask) {
                if (!result.empty()) {
                    result += ", ";
                }
                result += mask;
            }
            return result;
        }()
    );

    return cfg;
}

}  // namespace csv_median

#endif  // CSV_MEDIAN_CALCULATOR_CONFIG_PARSER_HPP
