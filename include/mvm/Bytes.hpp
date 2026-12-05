/**
 * @file Bytes.hpp
 * @brief Чтение и запись целых чисел в формате little-endian.
 *
 * Байткод и бинарный файл программы всегда хранят числа в little-endian
 * независимо от архитектуры машины, поэтому файл .mvm, собранный на одной
 * машине, запускается на любой другой.
 */
#pragma once

#include <cstdint>
#include <vector>

namespace mvm::bytes {

/// Прочитать беззнаковое целое из @p N байт начиная с @p p.
template <typename T, int N = sizeof(T)>
inline T read_le(const uint8_t* p) {
    uint64_t v = 0;
    for (int i = N - 1; i >= 0; --i) v = (v << 8) | p[i];
    return static_cast<T>(v);
}

inline uint16_t read_u16(const uint8_t* p) { return read_le<uint16_t>(p); }  ///< 2 байта.
inline uint32_t read_u32(const uint8_t* p) { return read_le<uint32_t>(p); }  ///< 4 байта.
inline int64_t read_i64(const uint8_t* p) {                                   ///< 8 байт.
    return static_cast<int64_t>(read_le<uint64_t>(p));
}

/// Дописать @p v в конец @p out (N младших байт, little-endian).
template <typename T, int N = sizeof(T)>
inline void write_le(std::vector<uint8_t>& out, T v) {
    auto u = static_cast<uint64_t>(v);
    for (int i = 0; i < N; ++i) {
        out.push_back(static_cast<uint8_t>(u & 0xFF));
        u >>= 8;
    }
}

/// Перезаписать 4 байта по смещению @p pos (используется для патчинга меток).
inline void patch_u32(std::vector<uint8_t>& out, std::size_t pos, uint32_t v) {
    for (int i = 0; i < 4; ++i) out[pos + i] = static_cast<uint8_t>((v >> (8 * i)) & 0xFF);
}

}  // namespace mvm::bytes
