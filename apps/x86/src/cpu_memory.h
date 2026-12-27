#pragma once
// How the CPU reaches the memory. Only for cpu.cpp and system.cpp.
#include "cpu.h"

#ifndef X86_ROM_START
#define X86_ROM_START 0xc0000u
#define X86_ROM_END 0x100000u
#endif
#ifndef X86_VIDEO_SIZE // From A0000h
#define X86_VIDEO_SIZE 0x20000u
#endif

namespace x86 {
// The memory has bytes, but the RP2040 reads aligned words at once
template <class T> struct Word { typedef T __attribute__((may_alias)) Type; };
constexpr uint32_t kPageMask = RamPager::kPageSize - 1;

template <class T> inline T Cpu::load(uint8_t segment, uint32_t offset) {
    const Limits &limits = limits_[segment];
    const uint32_t linear = limits.base + offset;
    if (offset < limits.readEnd) {
        const Window &window = windows_[linear >> RamPager::kPageBits & (kWindows - 1)];
        // Also different if the address is not aligned
        if (window.readable == (linear & (~kPageMask | (sizeof(T) - 1))))
            return *reinterpret_cast<const typename Word<T>::Type *>(window.data + (linear & kPageMask));
    }
    checkLimit(segment, offset, sizeof(T), false);
    return loadSlowly(linear, sizeof(T), level_ == 3);
}
template <class T> inline void Cpu::save(uint8_t segment, uint32_t offset, T value) {
    const Limits &limits = limits_[segment];
    const uint32_t linear = limits.base + offset;
    if (offset < limits.writeEnd) {
        const Window &window = windows_[linear >> RamPager::kPageBits & (kWindows - 1)];
        if (window.writable == (linear & (~kPageMask | (sizeof(T) - 1)))) {
            *reinterpret_cast<typename Word<T>::Type *>(window.data + (linear & kPageMask)) = value;
            return;
        }
    }
    checkLimit(segment, offset, sizeof(T), true);
    saveSlowly(linear, sizeof(T), value, level_ == 3);
}
template <class T> inline T Cpu::loadToModify(uint8_t segment, uint32_t offset) {
    const Limits &limits = limits_[segment];
    const uint32_t linear = limits.base + offset;
    if (offset < limits.writeEnd) {
        const Window &window = windows_[linear >> RamPager::kPageBits & (kWindows - 1)];
        if (window.writable == (linear & (~kPageMask | (sizeof(T) - 1)))) {
            modified_ = window.data + (linear & kPageMask);
            return *reinterpret_cast<const typename Word<T>::Type *>(modified_);
        }
    }
    checkLimit(segment, offset, sizeof(T), true);
    const bool isUser = level_ == 3;
    open(linear, true, isUser);
    if ((linear & kPageMask) + sizeof(T) > RamPager::kPageSize) open(linear + sizeof(T) - 1, true, isUser);
    modified_ = nullptr; // writeBack stores it in the usual way
    return loadSlowly(linear, sizeof(T), isUser);
}

template <class T> inline void Cpu::push(T value) {
    uint32_t pointer = r_[SP] - sizeof(T);
    if (!stackWide_) pointer &= 0xffff;
    save<T>(SS, pointer, value);
    setStack(pointer);
}
template <class T> inline T Cpu::pop() {
    const uint32_t pointer = stackWide_ ? r_[SP] : r_[SP] & 0xffff;
    const T value = load<T>(SS, pointer);
    setStack(pointer + sizeof(T));
    return value;
}

template <class T> inline T Cpu::reg(uint8_t index) const {
    if (sizeof(T) == 1) return reinterpret_cast<const uint8_t *>(r_)[(index & 3) * 4 + (index >> 2)];
    return r_[index];
}
template <class T> inline void Cpu::setReg(uint8_t index, T value) {
    if (sizeof(T) == 1) reinterpret_cast<uint8_t *>(r_)[(index & 3) * 4 + (index >> 2)] = value;
    else if (sizeof(T) == 2) *reinterpret_cast<Word<uint16_t>::Type *>(&r_[index]) = value;
    else r_[index] = value;
}
template <class T> inline T Cpu::readOperand() { return modrm_ >= 0xc0 ? reg<T>(modrm_ & 7) : load<T>(segment_, offset_); }
template <class T> inline void Cpu::writeOperand(T value) {
    if (modrm_ >= 0xc0) setReg<T>(modrm_ & 7, value);
    else save<T>(segment_, offset_, value);
}
template <class T> inline T Cpu::modifyOperand() { return modrm_ >= 0xc0 ? reg<T>(modrm_ & 7) : loadToModify<T>(segment_, offset_); }
template <class T> inline void Cpu::writeBack(T value) {
    if (modrm_ >= 0xc0) setReg<T>(modrm_ & 7, value);
    else if (modified_) *reinterpret_cast<typename Word<T>::Type *>(modified_) = value;
    else save<T>(segment_, offset_, value);
}
template <> inline uint8_t Cpu::fetch() { return fetch8(); }
template <> inline uint16_t Cpu::fetch() { return fetch16(); }
template <> inline uint32_t Cpu::fetch() { return fetch32(); }
}
