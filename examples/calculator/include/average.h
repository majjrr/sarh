/**
 * @file average.h
 * @brief Расчёт среднего арифметического без хранения ряда.
 */
#pragma once

#include <cstddef>
#include <optional>

/**
 * @brief Накапливает измерения и вычисляет их среднее.
 *
 * Каждый вызов add() учитывает ещё одно значение.
 * Повторный вызов value() сохраняет накопленные данные.
 */
class Average {
public:
    /**
     * @brief Добавляет одно измерение к сумме.
     * @param measurement Конечное число в тех же единицах, что и остальные измерения.
     */
    void add(double measurement)
    {
        sum_ += measurement;
        ++count_;
    }

    /**
     * @brief Возвращает текущее среднее арифметическое.
     * @return Среднее всех измерений или std::nullopt для пустого ряда.
     */
    std::optional<double> value() const
    {
        if (count_ == 0)
            return std::nullopt;
        return static_cast<double>(sum_ / count_);
    }

private:
    long double sum_ = 0;    ///< Сумма принятых значений.
    std::size_t count_ = 0;  ///< Число измерений.
};
