#pragma once
#include <stddef.h>
#include <stdint.h>
constexpr int spi0 = 0, SPI_CPOL_1 = 1, SPI_CPHA_1 = 1, SPI_MSB_FIRST = 1;
inline void spi_init(int, int) {}
inline void spi_set_format(int, int, int, int, int) {}
void spi_write_blocking(int, const uint8_t *data, size_t size); // In the test
