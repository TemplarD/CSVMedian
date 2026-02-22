/**
 * \file csv_reader.hpp
 * \brief Чтение и парсинг CSV-файлов с биржевыми данными
 * \date 2026-02-22
 * \version 1.0.0
 */

#ifndef CSV_MEDIAN_CALCULATOR_CSV_READER_HPP
#define CSV_MEDIAN_CALCULATOR_CSV_READER_HPP

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <spdlog/spdlog.h>

namespace csv_median {

/**
 * \brief Структура записи биржевых данных
 */
struct trade_record {
    std::uint64_t receive_ts;    ///< Временная метка получения (микросекунды)
    std::uint64_t exchange_ts;   ///< Временная метка биржи (микросекунды)
    double price;                ///< Цена
    double quantity;             ///< Объем
    std::string side;            ///< Сторона (bid/ask)
    std::optional<int> rebuild;  ///< Флаг перестроения стакана (опционально)
};

/**
 * \brief Проверяет, соответствует ли имя файла маскам фильтрации
 * \param filename Имя файла для проверки
 * \param masks Список масок для фильтрации
 * \return true если файл подходит, false иначе
 */
inline bool matches_mask(
    const std::string_view filename,
    const std::vector<std::string>& masks)
{
    // Если маски пустые — принимаем все файлы
    if (masks.empty()) {
        return true;
    }

    // Проверяем наличие хотя бы одной маски в имени файла
    return std::ranges::any_of(masks, [filename](const std::string& mask) {
        return filename.find(mask) != std::string_view::npos;
    });
}

/**
 * \brief Находит CSV-файлы в директории с применением фильтрации по маскам
 * \param input_dir Директория для поиска
 * \param masks Список масок для фильтрации
 * \return Вектор путей к найденным файлам
 */
inline std::vector<std::filesystem::path> find_csv_files(
    const std::filesystem::path& input_dir,
    const std::vector<std::string>& masks)
{
    std::vector<std::filesystem::path> files;

    if (!std::filesystem::exists(input_dir)) {
        spdlog::error("Директория не существует: {}", input_dir.string());
        return files;
    }

    for (const auto& entry : std::filesystem::directory_iterator(input_dir)) {
        if (entry.is_regular_file() && entry.path().extension() == ".csv") {
            const auto filename = entry.path().filename().string();
            if (matches_mask(filename, masks)) {
                files.push_back(entry.path());
            }
        }
    }

    // Сортируем файлы для детерминированного порядка обработки
    std::ranges::sort(files);

    return files;
}

/**
 * \brief Разбирает строку CSV на поля по разделителю
 * \param line Строка для разбора
 * \param delimiter Разделитель полей
 * \return Вектор полей
 */
inline std::vector<std::string> split_csv_line(
    const std::string_view line,
    char delimiter = ';')
{
    std::vector<std::string> fields;
    std::size_t start = 0;

    while (start < line.size()) {
        const auto end = line.find(delimiter, start);
        if (end == std::string_view::npos) {
            fields.emplace_back(line.substr(start));
            break;
        }
        fields.emplace_back(line.substr(start, end - start));
        start = end + 1;
    }

    // Обрабатываем случай пустой строки в конце
    if (start == line.size() && !line.empty() && line.back() == delimiter) {
        fields.emplace_back("");
    }

    return fields;
}

/**
 * \brief Парсит одну строку CSV в структуру trade_record
 * \param fields Поля строки CSV
 * \param has_rebuild Флаг наличия колонки rebuild
 * \return trade_record или std::nullopt при ошибке парсинга
 */
inline std::optional<trade_record> parse_csv_record(
    const std::vector<std::string>& fields,
    bool has_rebuild)
{
    if (fields.size() < 5) {
        return std::nullopt;
    }

    trade_record record;

    try {
        record.receive_ts = std::stoull(fields[0]);
        record.exchange_ts = std::stoull(fields[1]);
        record.price = std::stod(fields[2]);
        record.quantity = std::stod(fields[3]);
        record.side = fields[4];

        if (has_rebuild && fields.size() >= 6) {
            record.rebuild = std::stoi(fields[5]);
        }

        return record;
    } catch (const std::exception& err) {
        spdlog::warn("Ошибка парсинга полей CSV: {}", err.what());
        return std::nullopt;
    }
}

/**
 * \brief Читает CSV-файл и возвращает вектор записей
 * \param file_path Путь к файлу
 * \return Вектор записей или std::nullopt при ошибке
 */
inline std::optional<std::vector<trade_record>> read_csv_file(
    const std::filesystem::path& file_path)
{
    spdlog::debug("Чтение файла: {}", file_path.string());

    std::ifstream file(file_path);
    if (!file.is_open()) {
        spdlog::error("Не удалось открыть файл: {}", file_path.string());
        return std::nullopt;
    }

    std::vector<trade_record> records;
    std::string line;
    std::size_t line_number = 0;
    bool header_parsed = false;
    bool has_rebuild = false;

    while (std::getline(file, line)) {
        ++line_number;

        // Пропускаем пустые строки
        if (line.empty() || std::ranges::all_of(line, [](char c) {
            return std::isspace(static_cast<unsigned char>(c));
        })) {
            continue;
        }

        // Первая строка — заголовок
        if (!header_parsed) {
            has_rebuild = line.find("rebuild") != std::string::npos;
            header_parsed = true;
            continue;
        }

        auto fields = split_csv_line(line, ';');
        auto record = parse_csv_record(fields, has_rebuild);

        if (!record) {
            spdlog::warn(
                "Пропущена строка {} в файле {}: некорректный формат",
                line_number,
                file_path.string()
            );
            continue;
        }

        records.push_back(std::move(*record));
    }

    spdlog::debug(
        "Файл {}: прочитано {} записей",
        file_path.string(),
        records.size()
    );

    return records;
}

/**
 * \brief Читает все CSV-файлы из директории и объединяет данные
 * \param input_dir Директория с файлами
 * \param masks Маски для фильтрации файлов
 * \return Вектор всех записей или std::nullopt при критической ошибке
 */
inline std::optional<std::vector<trade_record>> read_all_csv_files(
    const std::filesystem::path& input_dir,
    const std::vector<std::string>& masks)
{
    auto files = find_csv_files(input_dir, masks);

    if (files.empty()) {
        spdlog::warn("CSV-файлы не найдены в директории: {}", input_dir.string());
        return std::vector<trade_record>{};
    }

    spdlog::info("Найдено файлов: {}", files.size());
    for (const auto& file : files) {
        spdlog::info("  - {}", file.filename().string());
    }

    std::vector<trade_record> all_records;

    for (const auto& file : files) {
        auto records = read_csv_file(file);
        if (!records) {
            spdlog::error(
                "Критическая ошибка чтения файла: {}",
                file.string()
            );
            return std::nullopt;
        }
        all_records.insert(
            all_records.end(),
            std::make_move_iterator(records->begin()),
            std::make_move_iterator(records->end())
        );
    }

    return all_records;
}

/**
 * \brief Сортирует записи по временной метке receive_ts
 * \param records Вектор записей для сортировки
 */
inline void sort_records_by_timestamp(std::vector<trade_record>& records)
{
    std::ranges::sort(records, [](const trade_record& a, const trade_record& b) {
        return a.receive_ts < b.receive_ts;
    });
}

}  // namespace csv_median

#endif  // CSV_MEDIAN_CALCULATOR_CSV_READER_HPP
