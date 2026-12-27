#include "cpu.h"
#include "cpu_memory.h"

// On the console, all of this runs from the RAM, see CMakeLists.txt

// Calls a function for operands with 16 or 32 bits
#define WIDE(function, ...) do { if (prefix_.wide) function<uint32_t>(__VA_ARGS__); else function<uint16_t>(__VA_ARGS__); } while (0)

namespace x86 {
namespace {
constexpr int kStringPart = 256; // How often to repeat before looking for interrupts

inline bool evenParity(uint8_t value) {
    value ^= value >> 4;
    return !((0x6996 >> (value & 15)) & 1);
}
template <class T> struct Signed;
template <> struct Signed<uint8_t> { typedef int8_t Type; };
template <> struct Signed<uint16_t> { typedef int16_t Type; };
template <> struct Signed<uint32_t> { typedef int32_t Type; };
template <class T> inline int32_t extend(T value) { return static_cast<typename Signed<T>::Type>(value); }
template <class T> constexpr int kBits = 8 * sizeof(T);
}

uint32_t Cpu::flags() const {
    return 2 | carry_ >> 31 | (evenParity(sign_) ? PF : 0) | (half_ & 8) << 1 | (zero_ == 0 ? ZF : 0) | (sign_ >> 24 & SF) |
        (overflow() ? OF : 0) | control_;
}
void Cpu::setFlags(uint32_t value) {
    setCarry(value & CF, value & OF);
    half_ = value & AF ? 8 : 0;
    zero_ = value & ZF ? 0 : 1;
    sign_ = (value & SF) << 24 | (value & PF ? 0 : 1);
    control_ = value & (TF | IF | DF | IOPL | NT | RF | VM);
    updateAttention();
}

// ---- Memory ----

void Cpu::forgetWindows() {
    for (auto &list : allWindows_) for (Window &window : list) window.readable = window.writable = kNone;
    closeCode();
}
void Cpu::closeCode() {
    ipOffset_ = ip();
    next_ = codeEnd_ = code_ = nullptr;
    codeSize_ = 0;
}

uint32_t Cpu::translate(uint32_t linear, bool isWrite, bool isUser) {
    constexpr uint32_t Present = 1, Writable = 2, User = 4, Accessed = 0x20, Dirty = 0x40;
    const uint32_t page = linear & ~0xfffu;
    Translation &known = translations_[linear >> 12 & (kTranslations - 1)];
    const uint32_t needed = (isUser ? User | (isWrite ? Writable : 0) : 0) | (isWrite ? Dirty : 0);
    if (known.linear != page || (known.physical & needed) != needed) {
        const uint32_t code = (isWrite ? 2 : 0) | (isUser ? 4 : 0);
        const uint32_t directory = ((cr3_ & ~0xfffu) + (linear >> 22) * 4) & a20_;
        uint32_t entry = ram_.read32(directory);
        if (!(entry & Present)) { cr2_ = linear; fault(PAGE_FAULT, code); }
        const uint32_t table = ((entry & ~0xfffu) + (linear >> 12 & 0x3ff) * 4) & a20_;
        const uint32_t first = entry, rights = first | ~(Writable | User);
        entry = ram_.read32(table);
        if (!(entry & Present)) { cr2_ = linear; fault(PAGE_FAULT, code); }
        if (isUser && (~(entry & rights) & needed & (User | Writable))) { cr2_ = linear; fault(PAGE_FAULT, code | 1); }
        // Only an access that is possible leaves a trace
        if (!(first & Accessed)) ram_.write32(directory, first | Accessed);
        const uint32_t used = entry | Accessed | (isWrite ? Dirty : 0);
        if (used != entry) ram_.write32(table, used);
        known.linear = page;
        known.physical = used & rights;
    }
    return (known.physical & ~0xfffu) | (linear & 0xfff);
}

uint8_t *Cpu::open(uint32_t linear, bool isWrite, bool isUser) {
    const uint32_t page = linear & ~kPageMask;
    Window &window = allWindows_[isUser][linear >> RamPager::kPageBits & (kWindows - 1)];
    if ((isWrite ? window.writable : window.readable) == page) return window.data + (linear & kPageMask);
    const uint32_t physical = (cr0_ & PG ? translate(linear, isWrite, isUser) : linear) & a20_ & ~kPageMask;
    uint8_t *data = nullptr;
    // This can close all windows
    if (physical - 0xa0000 < X86_VIDEO_SIZE) data = bus_.map(physical, isWrite);
    else if (physical < RamPager::kSize && !(isWrite && physical >= X86_ROM_START && physical < X86_ROM_END))
        data = isWrite ? ram_.writable(physical) : const_cast<uint8_t *>(ram_.readable(physical));
    if (!data) { missing_ = physical; return nullptr; }
    if (window.readable != page) { window.readable = page; window.writable = kNone; }
    window.data = data;
    if (isWrite) window.writable = page;
    return data + (linear & kPageMask);
}
uint32_t Cpu::loadSlowly(uint32_t linear, uint32_t size, bool isUser) {
    uint32_t value = 0;
    if ((linear & kPageMask) + size <= RamPager::kPageSize) {
        const uint8_t *data = open(linear, false, isUser);
        if (!data) return bus_.load(missing_ + (linear & kPageMask), size);
        for (uint32_t i = 0; i < size; ++i) value |= static_cast<uint32_t>(data[i]) << i * 8;
        return value;
    }
    for (uint32_t i = 0; i < size; ++i) value |= (loadSlowly(linear + i, 1, isUser) & 0xff) << i * 8;
    return value;
}
void Cpu::saveSlowly(uint32_t linear, uint32_t size, uint32_t value, bool isUser) {
    if ((linear & kPageMask) + size <= RamPager::kPageSize) {
        uint8_t *data = open(linear, true, isUser);
        if (!data) bus_.save(missing_ + (linear & kPageMask), size, value);
        else for (uint32_t i = 0; i < size; ++i) data[i] = value >> i * 8;
        return;
    }
    open(linear, true, isUser); // Both pages have to be there before anything is written
    open(linear + size - 1, true, isUser);
    for (uint32_t i = 0; i < size; ++i) saveSlowly(linear + i, 1, value >> i * 8 & 0xff, isUser);
}

// ---- Code ----

void Cpu::openCode() {
    const uint32_t ip = this->ip(), limit = segments_[CS].limit;
    if (ip > limit) fault(PROTECTION_FAULT);
    const uint32_t linear = limits_[CS].base + ip, index = linear & kPageMask;
    const uint8_t *data = open(linear, false, level_ == 3);
    static const uint8_t missing[4] = {0xff, 0xff, 0xff, 0xff};
    const uint32_t before = !data || index > ip ? (data ? ip : 0) : index;
    uint32_t after = data ? RamPager::kPageSize - index : 1;
    if (limit - ip < after) after = limit - ip + 1;
    if (!data) data = missing;
    code_ = data - before;
    codeIp_ = ip - before;
    codeSize_ = before + after;
    next_ = data;
    codeEnd_ = data + after;
    ipOffset_ = ip - static_cast<uint32_t>(reinterpret_cast<uintptr_t>(data));
}
uint8_t Cpu::fetchSlowly() {
    openCode();
    return *next_++;
}
uint32_t Cpu::fetch16() {
    if (codeEnd_ - next_ >= 2) {
        const uint8_t *data = next_;
        next_ = data + 2;
        return data[0] | data[1] << 8;
    }
    const uint32_t low = fetch8();
    return low | fetch8() << 8;
}
uint32_t Cpu::fetch32() {
    if (codeEnd_ - next_ >= 4) {
        const uint8_t *data = next_;
        next_ = data + 4;
        return data[0] | data[1] << 8 | data[2] << 16 | static_cast<uint32_t>(data[3]) << 24;
    }
    const uint32_t low = fetch16();
    return low | fetch16() << 16;
}
void Cpu::setIp(uint32_t ip) {
    const uint32_t index = ip - codeIp_;
    if (index < codeSize_) { next_ = code_ + index; return; }
    closeCode();
    ipOffset_ = ip;
}
void Cpu::jumpTo(uint32_t ip) {
    if (ip > segments_[CS].limit) fault(PROTECTION_FAULT);
    setIp(ip);
}
void Cpu::jumpRelative(int32_t distance) {
    const uint32_t index = static_cast<uint32_t>(next_ - code_) + distance;
    if (index < codeSize_ && (prefix_.wide || codeIp_ < 0x10000)) { next_ = code_ + index; return; }
    const uint32_t target = ip() + distance;
    jumpTo(prefix_.wide ? target : target & 0xffff);
}

// ---- Operands ----

// Finds the operand that the second byte of an instruction describes
void Cpu::decode() {
    const uint8_t *data = next_;
    if (codeEnd_ - data < 7) { decodeSlowly(); return; }
    const uint32_t modrm = *data++;
    modrm_ = modrm;
    if (modrm >= 0xc0) { next_ = data; return; }
    if (!prefix_.wideAddress) { next_ = data; decodeNarrow(); return; }
    // The usual case is written out, as it is a lot faster than decodeWide
    uint32_t base = modrm & 7, segment = DS, offset;
    if (base == 4) {
        if (*data != 0x24) { next_ = data; decodeWide(); return; }
        ++data; // Only the pointer of the stack
    }
    if (base == 5 && modrm < 0x40) offset = 0;
    else {
        offset = r_[base];
        if (base == SP || base == BP) segment = SS;
    }
    if (modrm >= 0x80 || (base == 5 && modrm < 0x40)) {
        offset += data[0] | data[1] << 8 | data[2] << 16 | static_cast<uint32_t>(data[3]) << 24;
        data += 4;
    } else if (modrm >= 0x40) offset += static_cast<int8_t>(*data++);
    next_ = data;
    offset_ = offset;
    segment_ = prefix_.segment ? prefix_.segment - 1 : segment;
}
void Cpu::decodeSlowly() {
    modrm_ = fetch8();
    if (modrm_ >= 0xc0) return;
    if (prefix_.wideAddress) decodeWide();
    else decodeNarrow();
}
void Cpu::decodeNarrow() {
    uint8_t segment = DS;
    uint32_t offset;
    const uint8_t mode = modrm_ >> 6;
    switch (modrm_ & 7) {
        case 0: offset = r_[BX] + r_[SI]; break;
        case 1: offset = r_[BX] + r_[DI]; break;
        case 2: offset = r_[BP] + r_[SI]; segment = SS; break;
        case 3: offset = r_[BP] + r_[DI]; segment = SS; break;
        case 4: offset = r_[SI]; break;
        case 5: offset = r_[DI]; break;
        case 6:
            if (mode == 0) offset = fetch16();
            else { offset = r_[BP]; segment = SS; }
            break;
        default: offset = r_[BX]; break;
    }
    if (mode == 1) offset += static_cast<int8_t>(fetch8());
    else if (mode == 2) offset += fetch16();
    offset_ = offset & 0xffff;
    segment_ = dataSegment(segment);
}
void Cpu::decodeWide() {
    uint8_t segment = DS, base = modrm_ & 7;
    const uint8_t mode = modrm_ >> 6;
    uint32_t offset;
    if (base == 4) {
        const uint8_t scaled = fetch8(), index = scaled >> 3 & 7;
        base = scaled & 7;
        if (base == 5 && mode == 0) offset = fetch32();
        else {
            offset = r_[base];
            if (base == SP || base == BP) segment = SS;
        }
        if (index != 4) offset += r_[index] << (scaled >> 6);
        else if (base != 5 || mode != 0) offset <<= scaled >> 6; // As the real one does
    } else if (base == 5 && mode == 0) offset = fetch32();
    else {
        offset = r_[base];
        if (base == BP) segment = SS;
    }
    if (mode == 1) offset += static_cast<int8_t>(fetch8());
    else if (mode == 2) offset += fetch32();
    offset_ = offset;
    segment_ = dataSegment(segment);
}

// With 32 bits, a segment only uses half of the space, and nothing touches the rest
void Cpu::pushSegment(uint8_t index) {
    const uint32_t pointer = r_[SP] - (prefix_.wide ? 4 : 2);
    save<uint16_t>(SS, stackWide_ ? pointer : pointer & 0xffff, segments_[index].selector);
    setStack(pointer);
}
uint16_t Cpu::popSegment() {
    const uint16_t value = load<uint16_t>(SS, stackWide_ ? r_[SP] : r_[SP] & 0xffff);
    setStack(r_[SP] + (prefix_.wide ? 4 : 2));
    return value;
}

// ---- Calculations ----

template <class T> inline void Cpu::setResult(T value) {
    zero_ = value;
    sign_ = extend<T>(value);
}
template <class T> inline T Cpu::add(T a, T b, uint32_t carry) {
    const uint32_t result = a + b + carry;
    half_ = (a & b) | ((a | b) & ~result); // Has the carry out of each bit
    carry_ = half_ << (32 - kBits<T>);
    setResult<T>(result);
    return result;
}
template <class T> inline T Cpu::subtract(T a, T b, uint32_t carry) {
    const uint32_t result = a - b - carry;
    half_ = (~a & b) | ((~a | b) & result);
    carry_ = half_ << (32 - kBits<T>);
    setResult<T>(result);
    return result;
}
template <class T> inline T Cpu::logic(T value) {
    carry_ = half_ = 0;
    setResult<T>(value);
    return value;
}
template <class T> inline T Cpu::count(T value, bool isDown) {
    const bool before = carry();
    value = isDown ? subtract<T>(value, 1, 0) : add<T>(value, 1, 0);
    setCarry(before, overflow());
    return value;
}
// In the order of the opcodes. Comparing (7) returns a value that is not to be stored.
template <class T> T Cpu::calculate(uint8_t operation, T a, T b) {
    switch (operation) {
        case 0: return add<T>(a, b, 0);
        case 1: return logic<T>(a | b);
        case 2: return add<T>(a, b, carry());
        case 3: return subtract<T>(a, b, carry());
        case 4: return logic<T>(a & b);
        case 6: return logic<T>(a ^ b);
        default: return subtract<T>(a, b, 0);
    }
}

template <class T> T Cpu::shift(uint8_t operation, T value, uint8_t count) {
    constexpr int bits = kBits<T>;
    count &= 31;
    if (count == 0) return value;
    const bool sign = value >> (bits - 1);
    const bool isRound = count == bits || (sizeof(T) == 1 && !(count & 7)); // The last bit then is always the carry
    T result = value;
    bool carry;
    switch (operation) {
        case 0: case 1: {
            const uint8_t turn = operation == 0 ? count & (bits - 1) : (bits - count) & (bits - 1); // To the left
            if (turn) result = value << turn | value >> (bits - turn);
            const bool top = result >> (bits - 1);
            carry = operation == 0 ? result & 1 : top;
            setCarry(carry, operation == 0 ? top != carry : top != (result >> (bits - 2) & 1));
            return result;
        }
        case 2: case 3: {
            carry = this->carry();
            bool overflow = false;
            for (int i = count % (bits + 1); i > 0; --i) {
                const T before = result;
                if (operation == 2) { result = result << 1 | carry; carry = before >> (bits - 1); }
                else { result = result >> 1 | static_cast<T>(carry) << (bits - 1); carry = before & 1; }
            }
            if (operation == 2) overflow = carry != (result >> (bits - 1) & 1);
            else overflow = (result >> (bits - 1) & 1) != (result >> (bits - 2) & 1);
            setCarry(carry, overflow);
            return result;
        }
        case 5:
            carry = isRound ? sign : count < bits && (value >> (count - 1) & 1);
            result = count < bits ? value >> count : 0;
            setCarry(carry, count == 1 && sign);
            break;
        case 7: {
            const int32_t extended = extend<T>(value);
            carry = extended >> (count - 1) & 1;
            result = extended >> count;
            setCarry(carry, false);
            break;
        }
        default:
            carry = isRound ? value & 1 : count < bits && (value >> (bits - count) & 1);
            result = count < bits ? value << count : 0;
            setCarry(carry, carry != (result >> (bits - 1) & 1));
            break;
    }
    half_ = 0;
    setResult<T>(result);
    return result;
}
template <class T> void Cpu::shiftDouble(bool isRight, uint8_t count) {
    constexpr int bits = kBits<T>;
    count &= 31;
    const T a = modifyOperand<T>(), b = reg<T>(modrm_ >> 3 & 7);
    if (count == 0) return;
    // With 16 bits and a larger count, the second operand follows again
    uint64_t all;
    T result;
    bool carry;
    if (isRight) {
        all = static_cast<uint64_t>(a) | static_cast<uint64_t>(b) << bits;
        if (sizeof(T) == 2) all |= static_cast<uint64_t>(b) << 32;
        result = all >> count;
        carry = all >> (count - 1) & 1;
    } else {
        all = static_cast<uint64_t>(a) << bits | b;
        if (sizeof(T) == 2) all = all << (bits & 31) | b;
        constexpr int size = sizeof(T) == 2 ? 48 : 64;
        result = all >> (size - bits - count);
        carry = all >> (size - count) & 1;
    }
    setCarry(carry, (result ^ a) >> (bits - 1) & 1);
    half_ = 0;
    setResult<T>(result);
    writeBack<T>(result);
}

template <class T> void Cpu::multiplySigned(uint8_t index, T a, T b) {
    if (sizeof(T) == 4) {
        const int64_t product = static_cast<int64_t>(extend<T>(a)) * extend<T>(b);
        setReg<T>(index, product);
        const bool isLarge = product != static_cast<int32_t>(product);
        setCarry(isLarge, isLarge);
    } else {
        const int32_t product = extend<T>(a) * extend<T>(b);
        setReg<T>(index, product);
        const bool isLarge = product != extend<T>(product);
        setCarry(isLarge, isLarge);
    }
}
template <class T> void Cpu::group3() {
    constexpr int bits = kBits<T>;
    decode();
    const uint8_t operation = modrm_ >> 3 & 7;
    if (operation < 2) { const T value = fetch<T>(); logic<T>(readOperand<T>() & value); return; }
    if (operation == 2) { writeBack<T>(~modifyOperand<T>()); return; }
    if (operation == 3) { writeBack<T>(subtract<T>(0, modifyOperand<T>(), 0)); return; }
    const T value = readOperand<T>();
    if (operation == 4 || operation == 5) {
        T low, high;
        bool isLarge;
        if (operation == 4) {
            const uint64_t product = static_cast<uint64_t>(reg<T>(AX)) * value;
            low = product; high = product >> bits;
            isLarge = high != 0;
        } else {
            const int64_t product = static_cast<int64_t>(extend<T>(reg<T>(AX))) * extend<T>(value);
            low = product; high = product >> bits;
            isLarge = product != extend<T>(low);
        }
        setCarry(isLarge, isLarge);
        if (sizeof(T) == 1) setReg<uint16_t>(AX, high << 8 | low);
        else { setReg<T>(AX, low); setReg<T>(DX, high); }
        return;
    }
    if (value == 0) fault(DIVIDE_ERROR);
    T quotient, rest;
    if (operation == 6) {
        if constexpr (sizeof(T) == 4) {
            if (r_[DX] >= value) fault(DIVIDE_ERROR);
            const uint64_t dividend = static_cast<uint64_t>(r_[DX]) << 32 | r_[AX];
            // The usual case is a lot faster
            quotient = r_[DX] ? dividend / value : r_[AX] / value;
            rest = r_[AX] - static_cast<uint32_t>(quotient) * value;
        } else {
            const uint32_t dividend = sizeof(T) == 1 ? r_[AX] & 0xffff : r_[DX] << 16 | (r_[AX] & 0xffff);
            const uint32_t result = dividend / value;
            if (result >> bits) fault(DIVIDE_ERROR);
            quotient = result; rest = dividend - result * value;
        }
    } else {
        const int64_t divisor = extend<T>(value);
        const int64_t dividend = sizeof(T) == 1 ? static_cast<int16_t>(r_[AX]) :
            sizeof(T) == 2 ? static_cast<int32_t>(r_[DX] << 16 | (r_[AX] & 0xffff)) : static_cast<int64_t>(static_cast<uint64_t>(r_[DX]) << 32 | r_[AX]);
        if (divisor == -1 && dividend < -0x80000000ll) fault(DIVIDE_ERROR);
        const int64_t result = dividend / divisor;
        if (result != extend<T>(result)) fault(DIVIDE_ERROR);
        quotient = result; rest = dividend - result * divisor;
    }
    if (sizeof(T) == 1) setReg<uint16_t>(AX, rest << 8 | quotient);
    else { setReg<T>(AX, quotient); setReg<T>(DX, rest); }
}

// 4 BT, 5 BTS, 6 BTR, 7 BTC
template <class T> void Cpu::bitTest(uint8_t operation, bool isImmediate) {
    decode();
    uint32_t bit;
    if (isImmediate) {
        operation = modrm_ >> 3 & 7;
        if (operation < 4) invalid();
        bit = fetch8();
    } else {
        bit = reg<T>(modrm_ >> 3 & 7);
        if (modrm_ < 0xc0) { // Can be far away
            offset_ += (extend<T>(bit) >> (sizeof(T) == 2 ? 4 : 5)) * static_cast<int>(sizeof(T));
            if (!prefix_.wideAddress) offset_ &= 0xffff;
        }
    }
    bit &= kBits<T> - 1;
    const T mask = static_cast<T>(1) << bit, value = operation == 4 ? readOperand<T>() : modifyOperand<T>();
    if (operation == 5) writeBack<T>(value | mask);
    else if (operation == 6) writeBack<T>(value & ~mask);
    else if (operation == 7) writeBack<T>(value ^ mask);
    setCarry(value & mask, overflow());
}
template <class T> void Cpu::bitScan(bool isReverse) {
    decode();
    const uint32_t value = readOperand<T>();
    setZero(value == 0);
    if (value == 0) return;
    setReg<T>(modrm_ >> 3 & 7, isReverse ? 31 - __builtin_clz(value) : __builtin_ctz(value));
}

bool Cpu::condition(uint8_t code) const {
    bool result;
    switch (code >> 1 & 7) {
        case 0: result = overflow(); break;
        case 1: result = carry(); break;
        case 2: result = zero_ == 0; break;
        case 3: result = carry() || zero_ == 0; break;
        case 4: result = sign_ >> 31; break;
        case 5: result = evenParity(sign_); break;
        case 6: result = (sign_ >> 31) != overflow(); break;
        default: result = zero_ == 0 || (sign_ >> 31) != overflow(); break;
    }
    return result != (code & 1);
}

// Corrects the result of calculations with decimal digits
void Cpu::adjust(uint8_t opcode) {
    uint8_t al = r_[AX];
    const bool isLow = (al & 15) > 9 || half_ & 8;
    if (opcode == 0x27 || opcode == 0x2f) { // DAA, DAS
        const uint8_t before = al;
        const bool isHigh = before > 0x99 || carry();
        const uint8_t change = (isLow ? 6 : 0) + (isHigh ? 0x60 : 0);
        const bool borrows = opcode == 0x2f && isLow && before < 6;
        al = opcode == 0x27 ? al + change : al - change;
        setCarry(isHigh || borrows, false);
        setReg<uint8_t>(AX, al);
        setResult<uint8_t>(al);
    } else { // AAA, AAS
        uint16_t ax = r_[AX];
        if (isLow) ax = opcode == 0x37 ? ax + 0x106 : ax - 0x106;
        setCarry(isLow, false);
        setReg<uint16_t>(AX, ax & 0xff0f);
    }
    half_ = isLow ? 8 : 0;
}

// ---- Groups of instructions ----

template <class T> void Cpu::toMemory(uint8_t operation) {
    decode();
    const T value = reg<T>(modrm_ >> 3 & 7);
    if (operation == 7) subtract<T>(readOperand<T>(), value, 0);
    else writeBack<T>(calculate<T>(operation, modifyOperand<T>(), value));
}
template <class T> void Cpu::toRegister(uint8_t operation) {
    decode();
    const uint8_t index = modrm_ >> 3 & 7;
    const T value = readOperand<T>();
    if (operation == 7) subtract<T>(reg<T>(index), value, 0);
    else setReg<T>(index, calculate<T>(operation, reg<T>(index), value));
}
template <class T> void Cpu::toAccumulator(uint8_t operation) {
    const T value = fetch<T>();
    const T result = calculate<T>(operation, reg<T>(AX), value);
    if (operation != 7) setReg<T>(AX, result);
}
template <class T> void Cpu::immediate(uint8_t operation, T value) {
    if (operation == 7) subtract<T>(readOperand<T>(), value, 0);
    else writeBack<T>(calculate<T>(operation, modifyOperand<T>(), value));
}
template <class T> void Cpu::exchange() {
    decode();
    const uint8_t index = modrm_ >> 3 & 7;
    const T value = modifyOperand<T>();
    writeBack<T>(reg<T>(index));
    setReg<T>(index, value);
}

// The rest of a repeated MOVS or STOS, as far as it is in the same pages. The first one
// has opened them. This is most of the work when memory is copied or cleared.
template <class T> void Cpu::copyRun(uint8_t segment, uint32_t mask, uint32_t &count, bool isFill) {
    const uint32_t to = r_[DI] & mask, from = r_[SI] & mask;
    const uint32_t target = limits_[ES].base + to, source = limits_[segment].base + from;
    const Window &toWindow = windows_[target >> RamPager::kPageBits & (kWindows - 1)];
    const Window &fromWindow = windows_[source >> RamPager::kPageBits & (kWindows - 1)];
    if (to >= limits_[ES].writeEnd || toWindow.writable != (target & (~kPageMask | (sizeof(T) - 1)))) return;
    uint32_t run = count - 1; // The usual way does the last one
    const auto shorten = [&](uint32_t size) { if (size / sizeof(T) < run) run = size / sizeof(T); };
    shorten(RamPager::kPageSize - (target & kPageMask));
    shorten(limits_[ES].writeEnd - to);
    auto *data = reinterpret_cast<typename Word<T>::Type *>(toWindow.data + (target & kPageMask));
    if (isFill) {
        const T value = reg<T>(AX);
        for (uint32_t i = 0; i < run; ++i) data[i] = value;
    } else {
        if (from >= limits_[segment].readEnd || fromWindow.readable != (source & (~kPageMask | (sizeof(T) - 1)))) return;
        shorten(RamPager::kPageSize - (source & kPageMask));
        shorten(limits_[segment].readEnd - from);
        const auto *old = reinterpret_cast<const typename Word<T>::Type *>(fromWindow.data + (source & kPageMask));
        for (uint32_t i = 0; i < run; ++i) data[i] = old[i];
        r_[SI] = (r_[SI] & ~mask) | ((from + run * sizeof(T)) & mask);
    }
    r_[DI] = (r_[DI] & ~mask) | ((to + run * sizeof(T)) & mask);
    count -= run;
    r_[CX] = (r_[CX] & ~mask) | count;
    budget_ -= run >> 2;
}
// 0 MOVS, 1 CMPS, 3 STOS, 4 LODS, 5 SCAS
template <class T> void Cpu::string(uint8_t operation) {
    const uint8_t segment = dataSegment(DS);
    const uint32_t mask = prefix_.wideAddress ? ~0u : 0xffff;
    const int size = control_ & DF ? -static_cast<int>(sizeof(T)) : static_cast<int>(sizeof(T));
    const auto advance = [&](Register r) { r_[r] = (r_[r] & ~mask) | ((r_[r] + size) & mask); };
    uint32_t count = r_[CX] & mask;
    if (prefix_.repeat && count == 0) return;
    for (int i = 0; i < kStringPart; ++i) {
        const uint32_t from = r_[SI] & mask, to = r_[DI] & mask;
        switch (operation) {
            case 0: save<T>(ES, to, load<T>(segment, from)); advance(SI); advance(DI); break;
            case 1: {
                const T a = load<T>(segment, from);
                subtract<T>(a, load<T>(ES, to), 0);
                advance(SI); advance(DI); break;
            }
            case 3: save<T>(ES, to, reg<T>(AX)); advance(DI); break;
            case 4: setReg<T>(AX, load<T>(segment, from)); advance(SI); break;
            default: subtract<T>(reg<T>(AX), load<T>(ES, to), 0); advance(DI); break;
        }
        if (!prefix_.repeat) return;
        --count;
        r_[CX] = (r_[CX] & ~mask) | count;
        --budget_;
        // The prefix says whether to go on while the values are the same or different
        if (count == 0 || ((operation == 1 || operation == 5) && (zero_ == 0) != (prefix_.repeat == 0xf3))) return;
        if ((operation == 0 || operation == 3) && size > 0 && count > 1) copyRun<T>(segment, mask, count, operation == 3);
    }
    // Starts again to let interrupts through
    setIp(start_);
}

template <class T> T Cpu::readPort(uint16_t port) {
    requirePort(port, sizeof(T));
    if (sizeof(T) == 1) return bus_.in(port);
    const uint32_t low = bus_.in16(port);
    return sizeof(T) == 2 ? low : low | static_cast<uint32_t>(bus_.in16(port + 2)) << 16;
}
template <class T> void Cpu::writePort(uint16_t port, T value) {
    requirePort(port, sizeof(T));
    if (sizeof(T) == 1) { bus_.out(port, value); return; }
    bus_.out16(port, value);
    if (sizeof(T) == 4) bus_.out16(port + 2, static_cast<uint32_t>(value) >> 16);
}
template <class T> void Cpu::stringPort(bool isOut) {
    const uint32_t mask = prefix_.wideAddress ? ~0u : 0xffff;
    const int size = control_ & DF ? -static_cast<int>(sizeof(T)) : static_cast<int>(sizeof(T));
    const Register index = isOut ? SI : DI;
    const uint16_t port = r_[DX];
    requirePort(port, sizeof(T));
    if (prefix_.repeat && (r_[CX] & mask) == 0) return;
    for (int i = 0; i < kStringPart; ++i) {
        const uint32_t offset = r_[index] & mask;
        if (isOut) writePort<T>(port, load<T>(dataSegment(DS), offset));
        else {
            loadToModify<T>(ES, offset); // What comes from the port must not get lost
            save<T>(ES, offset, readPort<T>(port));
        }
        r_[index] = (r_[index] & ~mask) | ((r_[index] + size) & mask);
        if (!prefix_.repeat) return;
        r_[CX] = (r_[CX] & ~mask) | ((r_[CX] - 1) & mask);
        --budget_;
        if ((r_[CX] & mask) == 0) return;
    }
    setIp(start_);
}

template <class T> void Cpu::group5() {
    decode();
    const uint8_t operation = modrm_ >> 3 & 7;
    switch (operation) {
        case 0: case 1: writeBack<T>(count<T>(modifyOperand<T>(), operation == 1)); break;
        case 2: {
            const T target = readOperand<T>();
            if (target > segments_[CS].limit) fault(PROTECTION_FAULT);
            push<T>(ip());
            jumpTo(target);
            break;
        }
        case 4: jumpTo(readOperand<T>()); break;
        case 6: push<T>(readOperand<T>()); break;
        case 3: case 5: {
            if (modrm_ >= 0xc0) invalid();
            const T offset = load<T>(segment_, offset_);
            const uint32_t next = prefix_.wideAddress ? offset_ + sizeof(T) : (offset_ + sizeof(T)) & 0xffff;
            farTransfer(load<uint16_t>(segment_, next), offset, operation == 3);
            break;
        }
        default: invalid();
    }
}
template <class T> void Cpu::enter() {
    const uint16_t size = fetch16();
    const uint8_t level = fetch8() & 31;
    keepStack();
    push<T>(r_[BP]);
    const uint32_t frame = r_[SP];
    uint32_t pointer = r_[BP];
    for (int i = 1; i < level; ++i) {
        pointer -= sizeof(T);
        push<T>(load<T>(SS, stackWide_ ? pointer : pointer & 0xffff));
    }
    if (level > 0) push<T>(frame);
    // The rest of the frame has to be there
    const uint32_t end = r_[SP] - size;
    setStack(end);
    loadToModify<T>(SS, stackWide_ ? end : end & 0xffff);
    release();
    setReg<T>(BP, frame);
}
template <class T> void Cpu::leave() {
    const uint32_t pointer = stackWide_ ? r_[BP] : r_[BP] & 0xffff;
    const T value = load<T>(SS, pointer);
    setStack(pointer + sizeof(T));
    setReg<T>(BP, value);
}
template <class T> void Cpu::loadFar(uint8_t segment) {
    decodeMemory();
    const T offset = load<T>(segment_, offset_);
    const uint32_t next = prefix_.wideAddress ? offset_ + sizeof(T) : (offset_ + sizeof(T)) & 0xffff;
    loadSegment(segment, load<uint16_t>(segment_, next));
    setReg<T>(modrm_ >> 3 & 7, offset);
}
template <class T> void Cpu::checkBounds() {
    decodeMemory();
    const int32_t index = extend<T>(reg<T>(modrm_ >> 3 & 7));
    const T low = load<T>(segment_, offset_);
    const T high = load<T>(segment_, prefix_.wideAddress ? offset_ + sizeof(T) : (offset_ + sizeof(T)) & 0xffff);
    if (index < extend<T>(low) || index > extend<T>(high)) fault(BOUND_ERROR);
}

// ---- Running ----

// Returns whether to run the next instruction in the usual way
bool Cpu::handleAttention() {
    if (shadow_) { // One more instruction runs before the next interrupt
        shadow_ = false;
        updateAttention();
    } else if (interrupt_ && control_ & IF) {
        halted_ = false;
        start_ = ip();
        interrupt(bus_.acknowledge(), Source::Device);
        updateAttention();
    }
    if (halted_) return false;
    if (!(control_ & TF)) return true;
    // One step for a debugger
    stepBudget_ = budget_ - 1;
    budget_ = 1;
    attention_ = 0;
    executeLoop();
    endStep();
    if (control_ & TF && !shadow_) {
        debug_[6] |= 0x4000;
        interrupt(DEBUG_TRAP, Source::Exception);
        updateAttention();
    }
    return false;
}

// Returns the opcode after the prefixes
uint8_t Cpu::readPrefixes(uint8_t opcode) {
    bool isLocked = false;
    for (int length = 1;; ++length) { // Prefixes
        if ((opcode & 0xe7) == 0x26) prefix_.segment = (opcode >> 3 & 3) + 1;
        else if (opcode < 0x64 || (opcode > 0x67 && opcode < 0xf0)) break;
        else if (opcode == 0x64 || opcode == 0x65) prefix_.segment = opcode - 0x64 + FS + 1;
        else if (opcode == 0x66) prefix_.wide = !defaultPrefix_.wide;
        else if (opcode == 0x67) prefix_.wideAddress = !defaultPrefix_.wideAddress;
        else if (opcode == 0xf2 || opcode == 0xf3) prefix_.repeat = opcode;
        else if (opcode == 0xf0) isLocked = true;
        else break;
        if (length == 15) fault(PROTECTION_FAULT);
        opcode = fetch8();
    }
    if (isLocked) checkLock(opcode);
    return opcode;
}

// All in one function, as this runs for each instruction
void Cpu::executeLoop() {
    while (budget_ > 0) {
    if (attention_ && !handleAttention()) {
        if (halted_) break;
        continue;
    }
    --budget_;
    start_ = ip();
    prefix_ = defaultPrefix_;
    uint8_t opcode = fetch8();
dispatch:
    switch (opcode) {
        case 0x26: case 0x2e: case 0x36: case 0x3e: case 0x64: case 0x65: case 0x66: case 0x67: case 0xf0: case 0xf2: case 0xf3:
            opcode = readPrefixes(opcode);
            goto dispatch;
#define ARITHMETIC(kind) case kind: case 0x08 + kind: case 0x10 + kind: case 0x18 + kind: case 0x20 + kind: case 0x28 + kind: case 0x30 + kind: case 0x38 + kind
        ARITHMETIC(0): toMemory<uint8_t>(opcode >> 3); break;
        ARITHMETIC(1): WIDE(toMemory, opcode >> 3); break;
        ARITHMETIC(2): toRegister<uint8_t>(opcode >> 3); break;
        ARITHMETIC(3): WIDE(toRegister, opcode >> 3); break;
        ARITHMETIC(4): toAccumulator<uint8_t>(opcode >> 3); break;
        ARITHMETIC(5): WIDE(toAccumulator, opcode >> 3); break;
        case 0x06: case 0x0e: case 0x16: case 0x1e: pushSegment(opcode >> 3); break;
        case 0x07: case 0x17: case 0x1f: {
            keepStack();
            loadSegment(opcode >> 3, popSegment());
            release();
            if (opcode == 0x17) startShadow();
            break;
        }
        case 0x0f: executeExtended(); break;
        case 0x27: case 0x2f: case 0x37: case 0x3f: adjust(opcode); break;
        case 0x40: case 0x41: case 0x42: case 0x43: case 0x44: case 0x45: case 0x46: case 0x47:
        case 0x48: case 0x49: case 0x4a: case 0x4b: case 0x4c: case 0x4d: case 0x4e: case 0x4f:
            if (prefix_.wide) r_[opcode & 7] = count<uint32_t>(r_[opcode & 7], opcode & 8);
            else setReg<uint16_t>(opcode & 7, count<uint16_t>(r_[opcode & 7], opcode & 8));
            break;
        case 0x50: case 0x51: case 0x52: case 0x53: case 0x54: case 0x55: case 0x56: case 0x57: pushWord(r_[opcode & 7]); break;
        case 0x58: case 0x59: case 0x5a: case 0x5b: case 0x5c: case 0x5d: case 0x5e: case 0x5f:
            if (prefix_.wide) { const uint32_t value = pop<uint32_t>(); r_[opcode & 7] = value; }
            else { const uint16_t value = pop<uint16_t>(); setReg<uint16_t>(opcode & 7, value); }
            break;
        case 0x60: {
            const uint32_t before = r_[SP];
            keepStack();
            for (int i = 0; i < 8; ++i) pushWord(i == SP ? before : r_[i]);
            release();
            break;
        }
        case 0x61: {
            uint32_t values[8];
            keepStack();
            for (int i = 7; i >= 0; --i) values[i] = popWord();
            release();
            // The real one also changes the unused half of the stack pointer
            if (prefix_.wide && !stackWide_) r_[SP] = (values[SP] & 0xffff0000u) | (r_[SP] & 0xffff);
            for (int i = 0; i < 8; ++i) if (i != SP) { if (prefix_.wide) r_[i] = values[i]; else setReg<uint16_t>(i, values[i]); }
            break;
        }
        case 0x62: WIDE(checkBounds); break;
        case 0x63: executeSystem(opcode); break;
        case 0x68: pushWord(prefix_.wide ? fetch32() : fetch16()); break;
        case 0x6a: pushWord(static_cast<int8_t>(fetch8())); break;
        case 0x69: case 0x6b: {
            decode();
            const uint32_t value = opcode == 0x6b ? static_cast<int8_t>(fetch8()) : prefix_.wide ? fetch32() : fetch16();
            if (prefix_.wide) multiplySigned<uint32_t>(modrm_ >> 3 & 7, readOperand<uint32_t>(), value);
            else multiplySigned<uint16_t>(modrm_ >> 3 & 7, readOperand<uint16_t>(), value);
            break;
        }
        case 0x6c: case 0x6e: stringPort<uint8_t>(opcode & 2); break;
        case 0x6d: case 0x6f: WIDE(stringPort, opcode & 2); break;
        case 0x70: case 0x71: case 0x72: case 0x73: case 0x74: case 0x75: case 0x76: case 0x77:
        case 0x78: case 0x79: case 0x7a: case 0x7b: case 0x7c: case 0x7d: case 0x7e: case 0x7f: {
            const int8_t distance = fetch8();
            if (condition(opcode)) jumpRelative(distance);
            break;
        }
        case 0x80: case 0x82: decode(); immediate<uint8_t>(modrm_ >> 3 & 7, fetch8()); break;
        case 0x81: decode(); WIDE(immediate, modrm_ >> 3 & 7, prefix_.wide ? fetch32() : fetch16()); break;
        case 0x83: decode(); WIDE(immediate, modrm_ >> 3 & 7, static_cast<int8_t>(fetch8())); break;
        case 0x84: decode(); logic<uint8_t>(readOperand<uint8_t>() & reg<uint8_t>(modrm_ >> 3 & 7)); break;
        case 0x85:
            decode();
            if (prefix_.wide) logic<uint32_t>(readOperand<uint32_t>() & r_[modrm_ >> 3 & 7]);
            else logic<uint16_t>(readOperand<uint16_t>() & r_[modrm_ >> 3 & 7]);
            break;
        case 0x86: exchange<uint8_t>(); break;
        case 0x87: WIDE(exchange); break;
        case 0x88: decode(); writeOperand<uint8_t>(reg<uint8_t>(modrm_ >> 3 & 7)); break;
        case 0x89:
            decode();
            if (prefix_.wide) writeOperand<uint32_t>(r_[modrm_ >> 3 & 7]);
            else writeOperand<uint16_t>(r_[modrm_ >> 3 & 7]);
            break;
        case 0x8a: decode(); setReg<uint8_t>(modrm_ >> 3 & 7, readOperand<uint8_t>()); break;
        case 0x8b:
            decode();
            if (prefix_.wide) r_[modrm_ >> 3 & 7] = readOperand<uint32_t>();
            else setReg<uint16_t>(modrm_ >> 3 & 7, readOperand<uint16_t>());
            break;
        case 0x8c: {
            decode();
            const uint8_t index = modrm_ >> 3 & 7;
            if (index > GS) invalid();
            if (modrm_ >= 0xc0 && prefix_.wide) r_[modrm_ & 7] = segments_[index].selector;
            else writeOperand<uint16_t>(segments_[index].selector);
            break;
        }
        case 0x8d:
            decodeMemory();
            if (prefix_.wide) r_[modrm_ >> 3 & 7] = offset_;
            else setReg<uint16_t>(modrm_ >> 3 & 7, offset_);
            break;
        case 0x8e: {
            decode();
            const uint8_t index = modrm_ >> 3 & 7;
            if (index == CS || index > GS) invalid();
            loadSegment(index, readOperand<uint16_t>());
            if (index == SS) startShadow();
            break;
        }
        case 0x8f: {
            // The address is calculated with the new stack pointer
            keepStack();
            const uint32_t value = popWord();
            decode();
            if (modrm_ >> 3 & 7) invalid();
            if (prefix_.wide) writeOperand<uint32_t>(value);
            else writeOperand<uint16_t>(value);
            release();
            break;
        }
        case 0x90: break;
        case 0x91: case 0x92: case 0x93: case 0x94: case 0x95: case 0x96: case 0x97: {
            const uint32_t value = r_[opcode & 7], other = r_[AX];
            if (prefix_.wide) { r_[opcode & 7] = other; r_[AX] = value; }
            else { setReg<uint16_t>(opcode & 7, other); setReg<uint16_t>(AX, value); }
            break;
        }
        case 0x98:
            if (prefix_.wide) r_[AX] = static_cast<int16_t>(r_[AX]);
            else setReg<uint16_t>(AX, static_cast<int8_t>(r_[AX]));
            break;
        case 0x99:
            if (prefix_.wide) r_[DX] = static_cast<int32_t>(r_[AX]) >> 31;
            else setReg<uint16_t>(DX, r_[AX] & 0x8000 ? 0xffff : 0);
            break;
        case 0x9a: case 0xea: {
            const uint32_t offset = prefix_.wide ? fetch32() : fetch16();
            farTransfer(fetch16(), offset, opcode == 0x9a);
            break;
        }
        case 0x9c: if (isVirtual()) requireIopl(); pushWord(flags() & ~(VM | RF)); break;
        case 0x9d: popFlags(); break;
        case 0x9e: {
            const bool overflow = this->overflow();
            setFlags((flags() & ~0xffu) | (r_[AX] >> 8 & 0xff));
            setCarry(carry(), overflow);
            break;
        }
        case 0x9f: setReg<uint8_t>(4, flags()); break;
        case 0xa0: setReg<uint8_t>(AX, load<uint8_t>(dataSegment(DS), prefix_.wideAddress ? fetch32() : fetch16())); break;
        case 0xa1: {
            const uint32_t offset = prefix_.wideAddress ? fetch32() : fetch16();
            if (prefix_.wide) r_[AX] = load<uint32_t>(dataSegment(DS), offset);
            else setReg<uint16_t>(AX, load<uint16_t>(dataSegment(DS), offset));
            break;
        }
        case 0xa2: save<uint8_t>(dataSegment(DS), prefix_.wideAddress ? fetch32() : fetch16(), r_[AX]); break;
        case 0xa3: {
            const uint32_t offset = prefix_.wideAddress ? fetch32() : fetch16();
            if (prefix_.wide) save<uint32_t>(dataSegment(DS), offset, r_[AX]);
            else save<uint16_t>(dataSegment(DS), offset, r_[AX]);
            break;
        }
        case 0xa8: logic<uint8_t>(r_[AX] & fetch8()); break;
        case 0xa9: if (prefix_.wide) logic<uint32_t>(r_[AX] & fetch32()); else logic<uint16_t>(r_[AX] & fetch16()); break;
        case 0xa4: string<uint8_t>(0); break;
        case 0xa5: WIDE(string, 0); break;
        case 0xa6: string<uint8_t>(1); break;
        case 0xa7: WIDE(string, 1); break;
        case 0xaa: string<uint8_t>(3); break;
        case 0xab: WIDE(string, 3); break;
        case 0xac: string<uint8_t>(4); break;
        case 0xad: WIDE(string, 4); break;
        case 0xae: string<uint8_t>(5); break;
        case 0xaf: WIDE(string, 5); break;
        case 0xb0: case 0xb1: case 0xb2: case 0xb3: case 0xb4: case 0xb5: case 0xb6: case 0xb7: setReg<uint8_t>(opcode & 7, fetch8()); break;
        case 0xb8: case 0xb9: case 0xba: case 0xbb: case 0xbc: case 0xbd: case 0xbe: case 0xbf:
            if (prefix_.wide) r_[opcode & 7] = fetch32();
            else setReg<uint16_t>(opcode & 7, fetch16());
            break;
        case 0xc0: case 0xd0: case 0xd2: {
            decode();
            const uint8_t count = opcode == 0xc0 ? fetch8() : opcode == 0xd0 ? 1 : r_[CX];
            writeBack<uint8_t>(shift<uint8_t>(modrm_ >> 3 & 7, modifyOperand<uint8_t>(), count));
            break;
        }
        case 0xc1: case 0xd1: case 0xd3: {
            decode();
            const uint8_t count = opcode == 0xc1 ? fetch8() : opcode == 0xd1 ? 1 : r_[CX];
            if (prefix_.wide) writeBack<uint32_t>(shift<uint32_t>(modrm_ >> 3 & 7, modifyOperand<uint32_t>(), count));
            else writeBack<uint16_t>(shift<uint16_t>(modrm_ >> 3 & 7, modifyOperand<uint16_t>(), count));
            break;
        }
        case 0xc2: case 0xc3: {
            const uint16_t size = opcode == 0xc2 ? fetch16() : 0;
            keepStack();
            const uint32_t target = popWord();
            jumpTo(target);
            release();
            if (size) setStack(r_[SP] + size);
            break;
        }
        case 0xc4: WIDE(loadFar, ES); break;
        case 0xc5: WIDE(loadFar, DS); break;
        case 0xc6: { decode(); if (modrm_ >> 3 & 7) invalid(); const uint8_t value = fetch8(); writeOperand<uint8_t>(value); break; }
        case 0xc7:
            decode();
            if (modrm_ >> 3 & 7) invalid();
            if (prefix_.wide) { const uint32_t value = fetch32(); writeOperand<uint32_t>(value); }
            else { const uint16_t value = fetch16(); writeOperand<uint16_t>(value); }
            break;
        case 0xc8: WIDE(enter); break;
        case 0xc9: WIDE(leave); break;
        case 0xca: farReturn(fetch16()); break;
        case 0xcb: farReturn(0); break;
        case 0xcc: interrupt(BREAKPOINT, Source::Program); break;
        case 0xcd: {
            const uint8_t number = fetch8();
            if (isVirtual()) requireIopl();
            interrupt(number, Source::Program);
            break;
        }
        case 0xce: if (overflow()) interrupt(OVERFLOW_TRAP, Source::Program); break;
        case 0xcf: interruptReturn(); break;
        case 0xd4: { // AAM
            const uint8_t base = fetch8(), value = r_[AX];
            if (base == 0) fault(DIVIDE_ERROR);
            setReg<uint16_t>(AX, value / base << 8 | value % base);
            logic<uint8_t>(r_[AX]);
            break;
        }
        case 0xd5: { // AAD
            const uint8_t base = fetch8();
            setReg<uint16_t>(AX, add<uint8_t>((r_[AX] >> 8 & 0xff) * base, r_[AX], 0));
            break;
        }
        case 0xd6: setReg<uint8_t>(AX, carry() ? 0xff : 0); break;
        case 0xd7: {
            const uint32_t offset = r_[BX] + (r_[AX] & 0xff);
            setReg<uint8_t>(AX, load<uint8_t>(dataSegment(DS), prefix_.wideAddress ? offset : offset & 0xffff));
            break;
        }
        case 0x9b: case 0xd8: case 0xd9: case 0xda: case 0xdb: case 0xdc: case 0xdd: case 0xde: case 0xdf: coprocessor(opcode); break;
        case 0xe0: case 0xe1: case 0xe2: {
            const int8_t distance = fetch8();
            const uint32_t mask = prefix_.wideAddress ? ~0u : 0xffff, left = (r_[CX] - 1) & mask;
            if (left != 0 && (opcode == 0xe2 || (zero_ == 0) == (opcode == 0xe1))) jumpRelative(distance);
            r_[CX] = (r_[CX] & ~mask) | left;
            break;
        }
        case 0xe3: {
            const int8_t distance = fetch8();
            if ((prefix_.wideAddress ? r_[CX] : r_[CX] & 0xffff) == 0) jumpRelative(distance);
            break;
        }
        case 0xe4: case 0xec: setReg<uint8_t>(AX, readPort<uint8_t>(opcode == 0xe4 ? fetch8() : r_[DX])); break;
        case 0xe5: case 0xed: {
            const uint16_t port = opcode == 0xe5 ? fetch8() : r_[DX];
            if (prefix_.wide) r_[AX] = readPort<uint32_t>(port);
            else setReg<uint16_t>(AX, readPort<uint16_t>(port));
            break;
        }
        case 0xe6: case 0xee: writePort<uint8_t>(opcode == 0xe6 ? fetch8() : r_[DX], r_[AX]); break;
        case 0xe7: case 0xef: {
            const uint16_t port = opcode == 0xe7 ? fetch8() : r_[DX];
            if (prefix_.wide) writePort<uint32_t>(port, r_[AX]);
            else writePort<uint16_t>(port, r_[AX]);
            break;
        }
        case 0xe8: {
            const int32_t distance = prefix_.wide ? fetch32() : fetch16();
            keepStack();
            pushWord(ip());
            jumpRelative(distance);
            release();
            break;
        }
        case 0xe9: jumpRelative(prefix_.wide ? fetch32() : fetch16()); break;
        case 0xeb: jumpRelative(static_cast<int8_t>(fetch8())); break;
        case 0xf1: interrupt(DEBUG_TRAP, Source::Exception); break;
        case 0xf4: halt(); break;
        case 0xf5: setCarry(!carry(), overflow()); break;
        case 0xf6: group3<uint8_t>(); break;
        case 0xf7: WIDE(group3); break;
        case 0xf8: setCarry(false, overflow()); break;
        case 0xf9: setCarry(true, overflow()); break;
        case 0xfa: requireIopl(); control_ &= ~IF; break;
        case 0xfb: requireIopl(); if (!(control_ & IF)) { control_ |= IF; startShadow(); } break;
        case 0xfc: control_ &= ~DF; break;
        case 0xfd: control_ |= DF; break;
        case 0xfe: {
            decode();
            const uint8_t operation = modrm_ >> 3 & 7;
            if (operation > 1) invalid();
            writeBack<uint8_t>(count<uint8_t>(modifyOperand<uint8_t>(), operation == 1));
            break;
        }
        case 0xff: WIDE(group5); break;
        default: invalid();
    }
    }
}

// After the byte 0F
template <class T> void Cpu::compareExchange() {
    decode();
    const T value = modifyOperand<T>(), expected = reg<T>(AX);
    subtract<T>(expected, value, 0);
    const bool isSame = value == expected;
    writeBack<T>(isSame ? reg<T>(modrm_ >> 3 & 7) : value);
    if (!isSame) setReg<T>(AX, value);
}
template <class T> void Cpu::exchangeAdd() {
    decode();
    const T value = modifyOperand<T>(), sum = add<T>(value, reg<T>(modrm_ >> 3 & 7), 0);
    setReg<T>(modrm_ >> 3 & 7, value);
    writeBack<T>(sum);
}

void Cpu::executeExtended() {
    const uint8_t opcode = fetch8();
    switch (opcode) {
        case 0x80: case 0x81: case 0x82: case 0x83: case 0x84: case 0x85: case 0x86: case 0x87:
        case 0x88: case 0x89: case 0x8a: case 0x8b: case 0x8c: case 0x8d: case 0x8e: case 0x8f: {
            const int32_t distance = prefix_.wide ? fetch32() : static_cast<int16_t>(fetch16());
            if (condition(opcode)) jumpRelative(distance);
            break;
        }
        case 0x90: case 0x91: case 0x92: case 0x93: case 0x94: case 0x95: case 0x96: case 0x97:
        case 0x98: case 0x99: case 0x9a: case 0x9b: case 0x9c: case 0x9d: case 0x9e: case 0x9f:
            decode();
            writeOperand<uint8_t>(condition(opcode));
            break;
        case 0xa0: pushSegment(FS); break;
        case 0xa8: pushSegment(GS); break;
        case 0xa1: case 0xa9:
            keepStack();
            loadSegment(opcode == 0xa1 ? FS : GS, popSegment());
            release();
            break;
        case 0xa3: WIDE(bitTest, 4, false); break;
        case 0xab: WIDE(bitTest, 5, false); break;
        case 0xb3: WIDE(bitTest, 6, false); break;
        case 0xbb: WIDE(bitTest, 7, false); break;
        case 0xba: WIDE(bitTest, 0, true); break;
        case 0xa4: case 0xa5: case 0xac: case 0xad: {
            decode();
            const uint8_t count = opcode & 1 ? r_[CX] : fetch8();
            WIDE(shiftDouble, opcode & 8, count);
            break;
        }
        case 0xaf:
            decode();
            if (prefix_.wide) multiplySigned<uint32_t>(modrm_ >> 3 & 7, r_[modrm_ >> 3 & 7], readOperand<uint32_t>());
            else multiplySigned<uint16_t>(modrm_ >> 3 & 7, r_[modrm_ >> 3 & 7], readOperand<uint16_t>());
            break;
        case 0xb2: WIDE(loadFar, SS); startShadow(); break;
        case 0xb4: WIDE(loadFar, FS); break;
        case 0xb5: WIDE(loadFar, GS); break;
        case 0xb6: case 0xb7: case 0xbe: case 0xbf: {
            decode();
            uint32_t value;
            switch (opcode) {
                case 0xb6: value = readOperand<uint8_t>(); break;
                case 0xb7: value = readOperand<uint16_t>(); break;
                case 0xbe: value = static_cast<int8_t>(readOperand<uint8_t>()); break;
                default: value = static_cast<int16_t>(readOperand<uint16_t>()); break;
            }
            if (prefix_.wide) r_[modrm_ >> 3 & 7] = value;
            else setReg<uint16_t>(modrm_ >> 3 & 7, value);
            break;
        }
        case 0xbc: WIDE(bitScan, false); break;
        case 0xbd: WIDE(bitScan, true); break;
        // Three of the 486, as many programs for a 386 have them by mistake
        case 0xb0: compareExchange<uint8_t>(); break;
        case 0xb1: WIDE(compareExchange); break;
        case 0xc0: exchangeAdd<uint8_t>(); break;
        case 0xc1: WIDE(exchangeAdd); break;
        case 0xc8: case 0xc9: case 0xca: case 0xcb: case 0xcc: case 0xcd: case 0xce: case 0xcf:
            r_[opcode & 7] = __builtin_bswap32(r_[opcode & 7]);
            break;
        default: executeSystem(opcode); break;
    }
}
}
