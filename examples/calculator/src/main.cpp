/**
 * @file main.cpp
 * @brief Консольный ввод измерений и вывод результата.
 */
#include "average.h"

#include <cmath>
#include <iostream>
#include <sstream>

/**
 * @brief Вычисляет среднее значение аргументов командной строки.
 * @param argc Число аргументов с именем программы.
 * @param argv Имя программы и список чисел.
 * @retval 0 Ввод обработан.
 * @retval 1 Один из аргументов не является конечным числом.
 */
int main(int argc, char **argv)
{
    Average average;
    for (int i = 1; i < argc; ++i) {
        std::istringstream input(argv[i]);
        double value;
        if (!(input >> value) || !input.eof() || !std::isfinite(value)) {
            std::cerr << "Проверьте измерение № " << i << '\n';
            return 1;
        }
        average.add(value);
    }

    if (const auto mean = average.value())
        std::cout << *mean << '\n';
    else
        std::cout << "Нет измерений\n";
}
