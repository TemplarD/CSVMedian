/**
 * \file median_calculator.hpp
 * \brief Инкрементальный расчет медианы
 * \date 2026-02-22
 * \version 1.0.0
 */

#ifndef CSV_MEDIAN_CALCULATOR_MEDIAN_CALCULATOR_HPP
#define CSV_MEDIAN_CALCULATOR_MEDIAN_CALCULATOR_HPP

#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

#include "csv_reader.hpp"

namespace csv_median {

/**
 * \brief Результат расчета медианы для одной записи
 */
struct median_result {
    std::uint64_t receive_ts;   ///< Временная метка
    double median;              ///< Значение медианы
};

/**
 * \brief Калькулятор инкрементальной медианы
 *
 * Хранит все значения и вычисляет медиану по мере добавления новых данных
 */
class incremental_median_calculator {
public:
    /**
     * \brief Добавляет значение и возвращает текущую медиану
     * \param price Цена для добавления
     * \return Текущая медиана после добавления значения
     */
    double add_price(double price)
    {
        values_.push_back(price);
        return calculate_median();
    }

    /**
     * \brief Возвращает количество обработанных значений
     */
    std::size_t count() const noexcept
    {
        return values_.size();
    }

    /**
     * \brief Сбрасывает состояние калькулятора
     */
    void reset()
    {
        values_.clear();
    }

private:
    /**
     * \brief Вычисляет медиану текущего набора значений
     * \return Значение медианы
     */
    double calculate_median()
    {
        const std::size_t n = values_.size();
        if (n == 0) {
            return 0.0;
        }

        // Создаем копию для сортировки
        std::vector<double> sorted = values_;
        const auto mid = sorted.begin() + n / 2;

        // Используем nth_element для эффективного поиска медианы
        std::ranges::nth_element(sorted, mid);

        if (n % 2 == 1) {
            // Нечетное количество — медиана в середине
            return *mid;
        } else {
            // Четное количество — среднее двух центральных
            const auto prev_mid = mid - 1;
            return (*mid + *prev_mid) / 2.0;
        }
    }

    std::vector<double> values_;  ///< Все добавленные значения
};

/**
 * \brief Обрабатывает записи и вычисляет изменения медианы
 * \param records Отсортированные записи биржевых данных
 * \return Вектор результатов (только при изменении медианы)
 */
inline std::vector<median_result> calculate_median_changes(
    const std::vector<trade_record>& records)
{
    std::vector<median_result> results;
    incremental_median_calculator calculator;

    std::optional<double> previous_median;

    for (const auto& record : records) {
        const double current_median = calculator.add_price(record.price);

        // Записываем результат только при изменении медианы
        // или если это первое значение
        if (!previous_median.has_value() ||
            std::fabs(current_median - previous_median.value()) > 1e-9) {
            results.push_back({record.receive_ts, current_median});
            previous_median = current_median;
        }
    }

    return results;
}

/**
 * \brief Записывает результаты в CSV-файл
 * \param output_path Путь к выходному файлу
 * \param results Вектор результатов
 * \return true при успехе, false при ошибке
 */
inline bool write_results(
    const std::filesystem::path& output_path,
    const std::vector<median_result>& results)
{
    std::ofstream file(output_path);
    if (!file.is_open()) {
        spdlog::error("Не удалось создать выходной файл: {}", output_path.string());
        return false;
    }

    // Заголовок
    file << "receive_ts;price_median\n";

    // Данные с фиксированной точностью для цен
    file.precision(8);
    file << std::fixed;

    for (const auto& result : results) {
        file << result.receive_ts << ";" << result.median << "\n";
    }

    file.flush();
    if (!file.good()) {
        spdlog::error("Ошибка записи в файл: {}", output_path.string());
        return false;
    }

    return true;
}

}  // namespace csv_median

#endif  // CSV_MEDIAN_CALCULATOR_MEDIAN_CALCULATOR_HPP
