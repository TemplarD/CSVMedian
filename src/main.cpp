/**
 * \file main.cpp
 * \brief Точка входа приложения для расчета медианы цен из CSV-файлов
 * \date 2026-02-22
 * \version 1.0.0
 */

#include <cstdlib>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <spdlog/spdlog.h>
#include <spdlog/sinks/stdout_color_sinks.h>

#include "config_parser.hpp"
#include "csv_reader.hpp"
#include "median_calculator.hpp"

/**
 * \brief Версия приложения
 */
constexpr std::string_view app_version = "1.0.0";

/**
 * \brief Имя приложения для вывода
 */
constexpr std::string_view app_name = "csv_median_calculator";

/**
 * \brief Инициализирует логгер приложения
 */
void init_logger()
{
    auto logger = spdlog::stdout_color_mt("csv_median");
    logger->set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%^%l%$] %v");
    logger->set_level(spdlog::level::info);
    spdlog::set_default_logger(logger);
}

/**
 * \brief Парсит аргументы командной строки вручную
 * \param argc Количество аргументов
 * \param argv Массив аргументов
 * \return Путь к конфигурационному файлу или std::nullopt
 */
std::optional<std::filesystem::path> parse_command_line(
    int argc,
    char* argv[])
{
    std::optional<std::string> config_path;

    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];

        if (arg == "-h" || arg == "--help") {
            spdlog::info("Использование: {} [опции]", app_name);
            spdlog::info("Опции:");
            spdlog::info("  -h, --help              Показать справку");
            spdlog::info("  -v, --version           Показать версию");
            spdlog::info(
                "  -config, --config <path>  Путь к конфигурационному файлу"
            );
            spdlog::info(
                "  -cfg <path>             Путь к конфигурационному файлу (алиас)"
            );
            std::exit(EXIT_SUCCESS);
        }

        if (arg == "-v" || arg == "--version") {
            spdlog::info("{} v{}", app_name, app_version);
            std::exit(EXIT_SUCCESS);
        }

        if ((arg == "-config" || arg == "--config") && i + 1 < argc) {
            config_path = argv[++i];
        } else if (arg == "-cfg" && i + 1 < argc) {
            config_path = argv[++i];
        }
    }

    if (config_path.has_value()) {
        return std::filesystem::path(config_path.value());
    }

    // Если конфиг не указан, ищем config.toml в директории исполняемого файла
    const auto exe_path = std::filesystem::weakly_canonical(
        std::filesystem::path(argv[0])
    ).parent_path();

    const auto default_config = exe_path / "config.toml";
    if (std::filesystem::exists(default_config)) {
        spdlog::debug("Используется конфиг по умолчанию: {}", default_config.string());
        return default_config;
    }

    // Если и там нет, ищем в текущей рабочей директории
    const auto cwd_config = std::filesystem::current_path() / "config.toml";
    if (std::filesystem::exists(cwd_config)) {
        spdlog::debug(
            "Используется конфиг из рабочей директории: {}",
            cwd_config.string()
        );
        return cwd_config;
    }

    spdlog::error(
        "Конфигурационный файл не найден. "
        "Укажите через -config или поместите config.toml в директорию приложения"
    );
    return std::nullopt;
}

/**
 * \brief Определяет путь к выходному файлу
 * \param cfg Конфигурация приложения
 * \return Путь к выходному файлу
 */
std::filesystem::path determine_output_path(const csv_median::config& cfg)
{
    std::filesystem::path output_dir;

    if (cfg.output_dir.has_value()) {
        output_dir = cfg.output_dir.value();
    } else {
        // Директория output в текущей рабочей директории
        output_dir = std::filesystem::current_path() / "output";
    }

    // Создаем директорию если не существует
    std::error_code ec;
    if (!std::filesystem::create_directories(output_dir, ec) && ec) {
        spdlog::error("Не удалось создать выходную директорию: {}", ec.message());
    }

    return output_dir / "median_result.csv";
}

/**
 * \brief Точка входа приложения
 * \param argc Количество аргументов командной строки
 * \param argv Массив аргументов
 * \return Код возврата (0 — успех, 1 — ошибка)
 */
auto main(int argc, char* argv[]) -> int
{
    init_logger();

    spdlog::info("Запуск приложения {} v{}", app_name, app_version);

    // Парсинг аргументов командной строки
    const auto config_path = parse_command_line(argc, argv);
    if (!config_path) {
        return EXIT_FAILURE;
    }

    // Чтение конфигурации
    const auto cfg = csv_median::parse_config(config_path.value());
    if (!cfg) {
        spdlog::error("Не удалось прочитать конфигурацию");
        return EXIT_FAILURE;
    }

    // Чтение и объединение CSV-файлов
    auto records = csv_median::read_all_csv_files(cfg->input_dir, cfg->filename_mask);
    if (!records) {
        spdlog::error("Критическая ошибка при чтении CSV-файлов");
        return EXIT_FAILURE;
    }

    if (records->empty()) {
        spdlog::warn("Нет записей для обработки");
        // Создаем пустой выходной файл с заголовком
        const auto output_path = determine_output_path(*cfg);
        std::ofstream file(output_path);
        file << "receive_ts;price_median\n";
        spdlog::info("Результат сохранен: {}", output_path.string());
        return EXIT_SUCCESS;
    }

    // Сортировка по временной метке
    csv_median::sort_records_by_timestamp(*records);

    spdlog::info("Прочитано записей: {}", records->size());

    // Расчет инкрементальной медианы
    const auto results = csv_median::calculate_median_changes(*records);

    spdlog::info("Записано изменений медианы: {}", results.size());

    // Запись результатов
    const auto output_path = determine_output_path(*cfg);
    if (!csv_median::write_results(output_path, results)) {
        spdlog::error("Не удалось записать результаты");
        return EXIT_FAILURE;
    }

    spdlog::info("Результат сохранен: {}", output_path.string());
    spdlog::info("Завершение работы");

    return EXIT_SUCCESS;
}
