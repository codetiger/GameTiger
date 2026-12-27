#include "cpu.h"
#include "cpu_memory.h"

// The part of the CPU that mostly operating systems use: segments, levels, interrupts and
// tasks. It is not needed often, so it stays in the flash.

namespace x86 {
namespace {
// Of a descriptor, in its upper half
constexpr uint32_t kPresent = 0x8000, kNoSystem = 0x1000, kAccessed = 0x100;
// Of the access that is stored for a segment
constexpr uint16_t kWide = 0x4000, kRealAccess = 0x93, kVirtualAccess = 0xf3;
enum : uint8_t { TASK_16 = 1, LDT = 2, CALL_16 = 4, TASK_GATE = 5, TASK_32 = 9, CALL_32 = 12, BUSY = 2 };

inline uint8_t levelOf(uint32_t high) { return high >> 13 & 3; }
inline uint8_t typeOf(uint32_t high) { return high >> 8 & 15; }
inline bool isCode(uint32_t high) { return (high & (kNoSystem | 0x800)) == (kNoSystem | 0x800); }
inline bool isConforming(uint32_t high) { return high & 0x400; }
inline bool isWritableData(uint32_t high) { return (high & (kNoSystem | 0xa00)) == (kNoSystem | 0x200); }
inline bool isReadable(uint32_t high) { return high & kNoSystem && (!(high & 0x800) || high & 0x200); }
inline uint32_t baseOf(uint32_t low, uint32_t high) { return low >> 16 | (high & 0xff) << 16 | (high & 0xff000000u); }
inline uint32_t limitOf(uint32_t low, uint32_t high) {
    const uint32_t limit = (low & 0xffff) | (high & 0xf0000);
    return high & 0x800000 ? limit << 12 | 0xfff : limit;
}
inline bool isNull(uint16_t selector) { return (selector & ~3) == 0; }
inline uint16_t errorOf(uint16_t selector) { return selector & ~3; }
}

Cpu::Cpu(RamPager &ram, Bus &bus) : ram_(ram), bus_(bus) {
    ram.context = this;
    ram.replaced = [](void *cpu) { static_cast<Cpu *>(cpu)->forgetWindows(); };
    reset();
}
void Cpu::reset() {
    forgetWindows();
    forgetTranslations();
    for (auto &value : r_) value = 0;
    r_[DX] = 0x300; // An 80386
    cr0_ = cr2_ = cr3_ = 0;
    for (auto &value : debug_) value = 0;
    gdt_ = {0, 0xffff};
    idt_ = {0, 0x3ff};
    ldt_ = task_ = {0, 0xffff, 0, 0};
    setFlags(0);
    updateLevel(0);
    for (int i = 0; i < 6; ++i) { segments_[i] = {0, 0xffff, 0, kRealAccess}; updateLimits(i); }
    setRealSegment(CS, 0xffff);
    setIp(0);
    kept_ = Kept::Nothing;
    delivering_ = -1;
    stepBudget_ = -1;
    halted_ = shadow_ = shutDown_ = isExternal_ = false;
    updateAttention();
}
Cpu::State Cpu::state() const {
    State state{};
    for (int i = 0; i < 8; ++i) { state.registers[i] = r_[i]; state.debug[i] = debug_[i]; }
    for (int i = 0; i < 6; ++i) state.segments[i] = segments_[i];
    state.ldt = ldt_; state.task = task_; state.gdt = gdt_; state.idt = idt_;
    state.ip = ip(); state.flags = flags();
    state.cr0 = cr0_; state.cr2 = cr2_; state.cr3 = cr3_;
    state.halted = halted_; state.level = level_; state.a20 = a20();
    return state;
}
void Cpu::setState(const State &state) {
    reset();
    for (int i = 0; i < 8; ++i) { r_[i] = state.registers[i]; debug_[i] = state.debug[i]; }
    ldt_ = state.ldt; task_ = state.task; gdt_ = state.gdt; idt_ = state.idt;
    cr0_ = state.cr0; cr2_ = state.cr2; cr3_ = state.cr3;
    setA20(state.a20);
    updateLevel(state.level);
    for (int i = 0; i < 6; ++i) { segments_[i] = state.segments[i]; updateLimits(i); }
    setIp(state.ip);
    setFlags(state.flags);
    halted_ = state.halted;
    updateAttention();
}
void Cpu::setA20(bool isOn) {
    const uint32_t mask = isOn ? ~0u : ~0x100000u;
    if (mask == a20_) return;
    a20_ = mask;
    forgetWindows();
    forgetTranslations();
}
void Cpu::forgetTranslations() { for (Translation &known : translations_) known.linear = kNone; }

// ---- Faults ----

void Cpu::run(int count) {
    budget_ = count;
    // Each fault jumps back to here, also one while the last one starts its handler
    if (setjmp(jump_)) { endStep(); handleFault(); }
    executeLoop();
    executed += count - budget_;
}
void Cpu::fault(uint8_t number, uint32_t error) {
    fault_ = number;
    error_ = error | (isExternal_ && number >= INVALID_TSS && number <= PROTECTION_FAULT ? 1 : 0);
    longjmp(jump_, 1);
}
void Cpu::keepAll() {
    kept_ = Kept::All;
    keptStack_ = r_[SP];
    keptControl_ = control_;
    keptLevel_ = level_;
    keptSegments_[0] = segments_[CS];
    keptSegments_[1] = segments_[SS];
}
void Cpu::handleFault() {
    if (kept_ != Kept::Nothing) r_[SP] = keptStack_;
    if (kept_ == Kept::All) {
        control_ = keptControl_;
        updateLevel(keptLevel_);
        segments_[CS] = keptSegments_[0];
        segments_[SS] = keptSegments_[1];
        updateLimits(CS);
        updateLimits(SS);
    }
    kept_ = Kept::Nothing;
    halted_ = false;
    setIp(start_);
    if (delivering_ >= 0) {
        const auto isSerious = [](int number) { return number == DIVIDE_ERROR || (number >= INVALID_TSS && number <= PROTECTION_FAULT); };
        if (delivering_ == DOUBLE_FAULT) {
            delivering_ = -1;
            halted_ = shutDown_ = true;
            updateAttention();
            return;
        }
        if ((isSerious(delivering_) && isSerious(fault_)) || (delivering_ == PAGE_FAULT && (isSerious(fault_) || fault_ == PAGE_FAULT))) {
            fault_ = DOUBLE_FAULT;
            error_ = 0;
        }
    }
    delivering_ = fault_;
    interrupt(fault_, Source::Exception, fault_ == DOUBLE_FAULT || (fault_ >= INVALID_TSS && fault_ <= PAGE_FAULT), error_);
    delivering_ = -1;
    updateAttention();
}

// ---- Segments ----

void Cpu::updateLimits(uint8_t index) {
    const Descriptor &segment = segments_[index];
    Limits &limits = limits_[index];
    limits.base = segment.base;
    limits.readEnd = limits.writeEnd = 0;
    // Everything else takes the slow way through checkLimit
    const bool isData = !(segment.access & 8), isUsable = (segment.access & 0x90) == 0x90;
    if (isUsable && !(isData && segment.access & 4) && !(segment.base & 3)) {
        const uint32_t end = segment.limit == ~0u ? ~0u : (segment.limit + 1) & ~3u;
        if (isData || segment.access & 2) limits.readEnd = end;
        if (isData && segment.access & 2) limits.writeEnd = end;
    }
    if (index == SS) stackWide_ = segment.access & kWide;
    if (index == CS) {
        defaultPrefix_.all = 0;
        defaultPrefix_.wide = defaultPrefix_.wideAddress = segment.access & kWide ? 1 : 0;
        closeCode();
    }
}
void Cpu::checkLimit(uint8_t index, uint32_t offset, uint32_t size, bool isWrite) {
    const Descriptor &segment = segments_[index];
    const bool isData = !(segment.access & 8);
    const uint32_t last = offset + size - 1;
    bool isRight = (segment.access & 0x90) == 0x90 && (isWrite ? isData && segment.access & 2 : isData || segment.access & 2) && last >= offset;
    if (isRight && isData && segment.access & 4) isRight = offset > segment.limit && last <= (segment.access & kWide ? ~0u : 0xffffu);
    else isRight = isRight && last <= segment.limit;
    if (!isRight) fault(index == SS ? STACK_FAULT : PROTECTION_FAULT);
}
void Cpu::updateLevel(uint8_t level) {
    if ((level == 3) != (level_ == 3)) closeCode();
    level_ = level;
    windows_ = allWindows_[level == 3];
}
void Cpu::setRealSegment(uint8_t index, uint16_t selector) {
    Descriptor &segment = segments_[index];
    segment.selector = selector;
    segment.base = selector << 4;
    if (isVirtual()) { segment.limit = 0xffff; segment.access = kVirtualAccess; }
    else segment.access = (segment.access & 0xff00) | kRealAccess; // Keeps the limit
    updateLimits(index);
}
void Cpu::setDescriptor(uint8_t index, uint16_t selector, uint32_t low, uint32_t high) {
    segments_[index] = {baseOf(low, high), limitOf(low, high), selector, static_cast<uint16_t>(high >> 8 & 0xf0ff)};
    updateLimits(index);
}
uint32_t Cpu::descriptorAddress(uint16_t selector) const { return (selector & 4 ? ldt_.base : gdt_.base) + (selector & ~7); }
bool Cpu::readDescriptor(uint16_t selector, uint32_t &low, uint32_t &high) {
    if (selector & 4 && !(ldt_.access & 0x80)) return false;
    if ((selector | 7u) > (selector & 4 ? ldt_.limit : gdt_.limit)) return false;
    const uint32_t address = descriptorAddress(selector);
    low = systemLoad32(address);
    high = systemLoad32(address + 4);
    return true;
}
void Cpu::requireDescriptor(uint16_t selector, uint32_t &low, uint32_t &high, uint8_t errorNumber) {
    if (!readDescriptor(selector, low, high)) fault(errorNumber, errorOf(selector));
}
void Cpu::markAccessed(uint16_t selector, uint32_t high) {
    if (!(high & kAccessed)) systemSave8(descriptorAddress(selector) + 5, high >> 8 | 1);
}
void Cpu::loadSegment(uint8_t index, uint16_t selector, uint8_t errorNumber) {
    if (!isProtected()) { setRealSegment(index, selector); return; }
    if (index == SS) { loadStack(selector, level_, errorNumber); return; }
    if (isNull(selector)) {
        segments_[index] = {0, 0, selector, 0};
        updateLimits(index);
        return;
    }
    uint32_t low, high;
    requireDescriptor(selector, low, high, errorNumber);
    const uint8_t level = levelOf(high);
    if (!isReadable(high) || (!(isCode(high) && isConforming(high)) && (level < (selector & 3) || level < level_))) fault(errorNumber, errorOf(selector));
    if (!(high & kPresent)) fault(NOT_PRESENT, errorOf(selector));
    markAccessed(selector, high);
    setDescriptor(index, selector, low, high | kAccessed);
}
void Cpu::loadStack(uint16_t selector, uint8_t level, uint8_t errorNumber) {
    if (isNull(selector)) fault(errorNumber, errorNumber == INVALID_TSS ? errorOf(selector) : 0);
    uint32_t low, high;
    requireDescriptor(selector, low, high, errorNumber);
    if ((selector & 3) != level || !isWritableData(high) || levelOf(high) != level) fault(errorNumber, errorOf(selector));
    if (!(high & kPresent)) fault(STACK_FAULT, errorOf(selector));
    markAccessed(selector, high);
    setDescriptor(SS, selector, low, high | kAccessed);
}
void Cpu::enterCode(uint16_t selector, uint32_t low, uint32_t high, uint8_t level) {
    markAccessed(selector, high);
    updateLevel(level);
    setDescriptor(CS, (selector & ~3) | level, low, high | kAccessed);
}
// A program must not keep segments that it could not load itself
void Cpu::adjustLevel() {
    for (uint8_t index : {ES, DS, FS, GS}) {
        const uint32_t high = segments_[index].access << 8;
        if (!isNull(segments_[index].selector) && !(isCode(high) && isConforming(high)) && levelOf(high) < level_) {
            segments_[index] = {0, 0, 0, 0};
            updateLimits(index);
        }
    }
}

// ---- Jumps to other segments ----

void Cpu::farTransfer(uint16_t selector, uint32_t offset, bool isCall) {
    keepAll();
    if (!isProtected()) {
        if (offset > segments_[CS].limit) fault(PROTECTION_FAULT);
        if (isCall) { pushWord(segments_[CS].selector); pushWord(ip()); }
        setRealSegment(CS, selector);
        setIp(offset);
        release();
        return;
    }
    if (isNull(selector)) fault(PROTECTION_FAULT);
    uint32_t low, high;
    requireDescriptor(selector, low, high);
    const uint8_t level = levelOf(high), type = typeOf(high), asked = selector & 3;
    if (high & kNoSystem) {
        if (!isCode(high) || (isConforming(high) ? level > level_ : asked > level_ || level != level_)) fault(PROTECTION_FAULT, errorOf(selector));
        if (!(high & kPresent)) fault(NOT_PRESENT, errorOf(selector));
        if (isCall) { pushWord(segments_[CS].selector); pushWord(ip()); }
        enterCode(selector, low, high, level_);
        jumpTo(offset);
    } else {
        if (level < level_ || level < asked) fault(PROTECTION_FAULT, errorOf(selector));
        const Switch kind = isCall ? Switch::Call : Switch::Jump;
        switch (type) {
            case TASK_16: case TASK_32:
                if (!(high & kPresent)) fault(NOT_PRESENT, errorOf(selector));
                switchTask(selector, low, high, kind);
                break;
            case TASK_GATE: {
                if (!(high & kPresent)) fault(NOT_PRESENT, errorOf(selector));
                const uint16_t task = low >> 16;
                if (task & 4) fault(PROTECTION_FAULT, errorOf(task));
                requireDescriptor(task, low, high);
                if (high & kNoSystem || (typeOf(high) != TASK_16 && typeOf(high) != TASK_32)) fault(PROTECTION_FAULT, errorOf(task));
                if (!(high & kPresent)) fault(NOT_PRESENT, errorOf(task));
                switchTask(task, low, high, kind);
                break;
            }
            case CALL_16: case CALL_32:
                if (!(high & kPresent)) fault(NOT_PRESENT, errorOf(selector));
                callGate(selector, low, high, isCall);
                break;
            default: fault(PROTECTION_FAULT, errorOf(selector));
        }
    }
    release();
}
void Cpu::readTaskStack(uint8_t level, uint16_t &selector, uint32_t &pointer) {
    const bool isWide = task_.access & 8;
    const uint32_t offset = isWide ? 4 + level * 8 : 2 + level * 4;
    if (offset + (isWide ? 5 : 3) > task_.limit) fault(INVALID_TSS, errorOf(task_.selector));
    pointer = isWide ? systemLoad32(task_.base + offset) : systemLoad16(task_.base + offset);
    selector = systemLoad16(task_.base + offset + (isWide ? 4 : 2));
}
void Cpu::callGate(uint16_t, uint32_t gateLow, uint32_t gateHigh, bool isCall) {
    const uint16_t selector = gateLow >> 16;
    const bool isWide = typeOf(gateHigh) & 8;
    const uint32_t offset = (gateLow & 0xffff) | (isWide ? gateHigh & 0xffff0000u : 0);
    if (isNull(selector)) fault(PROTECTION_FAULT);
    uint32_t low, high;
    requireDescriptor(selector, low, high);
    const uint8_t level = levelOf(high);
    if (!isCode(high) || level > level_ || (!isCall && !isConforming(high) && level != level_)) fault(PROTECTION_FAULT, errorOf(selector));
    if (!(high & kPresent)) fault(NOT_PRESENT, errorOf(selector));
    prefix_.wide = isWide;
    const uint32_t returnIp = ip();
    const uint16_t returnCode = segments_[CS].selector;
    if (isCall && !isConforming(high) && level < level_) {
        // To a more trusted level, which has its own stack
        const uint32_t count = gateHigh & 31, oldPointer = r_[SP];
        const uint16_t oldStack = segments_[SS].selector;
        uint32_t parameters[32];
        for (uint32_t i = 0; i < count; ++i) {
            const uint32_t from = oldPointer + i * (isWide ? 4 : 2);
            parameters[i] = isWide ? load<uint32_t>(SS, stackWide_ ? from : from & 0xffff) : load<uint16_t>(SS, stackWide_ ? from : from & 0xffff);
        }
        uint16_t stack;
        uint32_t pointer;
        readTaskStack(level, stack, pointer);
        updateLevel(level);
        loadStack(stack, level, INVALID_TSS);
        setStack(pointer);
        pushWord(oldStack);
        pushWord(oldPointer);
        for (uint32_t i = count; i > 0; --i) pushWord(parameters[i - 1]);
        pushWord(returnCode);
        pushWord(returnIp);
        enterCode(selector, low, high, level);
    } else {
        if (isCall) { pushWord(returnCode); pushWord(returnIp); }
        enterCode(selector, low, high, level_);
    }
    jumpTo(offset);
}

void Cpu::farReturn(uint32_t size) {
    keepAll();
    const uint32_t target = popWord();
    const uint16_t selector = popWord();
    if (!isProtected()) {
        if (target > segments_[CS].limit) fault(PROTECTION_FAULT);
        setRealSegment(CS, selector);
        setIp(target);
        setStack(r_[SP] + size);
    } else returnTo(selector, target, size);
    release();
}
// After reading both from the stack. The size is that of parameters to remove.
void Cpu::returnTo(uint16_t selector, uint32_t target, uint32_t size) {
    const uint8_t level = selector & 3;
    if (isNull(selector)) fault(PROTECTION_FAULT);
    uint32_t low, high;
    requireDescriptor(selector, low, high);
    if (level < level_ || !isCode(high) || (isConforming(high) ? levelOf(high) > level : levelOf(high) != level)) fault(PROTECTION_FAULT, errorOf(selector));
    if (!(high & kPresent)) fault(NOT_PRESENT, errorOf(selector));
    setStack(r_[SP] + size);
    if (level == level_) {
        enterCode(selector, low, high, level);
        jumpTo(target);
        return;
    }
    const uint32_t pointer = popWord();
    const uint16_t stack = popWord();
    loadStack(stack, level, PROTECTION_FAULT);
    if (stackWide_ && prefix_.wide) r_[SP] = pointer;
    else setReg<uint16_t>(SP, pointer);
    setStack(r_[SP] + size);
    enterCode(selector, low, high, level);
    jumpTo(target);
    adjustLevel();
}

// Only changes what the level may change
void Cpu::changeFlags(uint32_t value, bool isWide, uint8_t level) {
    uint32_t mask = CF | PF | AF | ZF | SF | TF | DF | OF | NT;
    if (level == 0) mask |= IOPL;
    if (level <= privilege()) mask |= IF;
    if (isWide) mask |= RF;
    setFlags((flags() & ~mask) | (value & mask));
}
void Cpu::popFlags() {
    if (isVirtual()) requireIopl();
    changeFlags(popWord() & ~RF, prefix_.wide, level_);
}
void Cpu::interruptReturn() {
    if (isVirtual()) requireIopl();
    if (isProtected() && control_ & NT) { // Back to the task before
        keepAll();
        const uint16_t selector = systemLoad16(task_.base);
        uint32_t low, high;
        if (selector & 4) fault(INVALID_TSS, errorOf(selector));
        requireDescriptor(selector, low, high, INVALID_TSS);
        if (high & kNoSystem || (typeOf(high) != (TASK_16 | BUSY) && typeOf(high) != (TASK_32 | BUSY))) fault(INVALID_TSS, errorOf(selector));
        if (!(high & kPresent)) fault(NOT_PRESENT, errorOf(selector));
        switchTask(selector, low, high, Switch::Return);
        release();
        return;
    }
    keepAll();
    const uint32_t target = popWord();
    const uint16_t selector = popWord();
    const uint32_t flags = popWord();
    const uint8_t level = level_;
    if (!isProtected()) {
        if (target > segments_[CS].limit) fault(PROTECTION_FAULT);
        setRealSegment(CS, selector);
        setIp(target);
    } else if (flags & VM && prefix_.wide && level_ == 0) {
        const uint32_t pointer = popWord();
        uint16_t values[5];
        for (uint16_t &value : values) value = popWord();
        setFlags(flags);
        updateLevel(3);
        const uint8_t order[] = {SS, ES, DS, FS, GS};
        for (int i = 0; i < 5; ++i) setRealSegment(order[i], values[i]);
        setRealSegment(CS, selector);
        r_[SP] = pointer;
        setIp(target & 0xffff);
        release();
        return;
    } else returnTo(selector, target, 0);
    release();
    changeFlags(flags, prefix_.wide, level);
}

// ---- Interrupts ----

void Cpu::interrupt(uint8_t number, Source source, bool hasError, uint32_t error) {
    keepAll();
    isExternal_ = source != Source::Program;
    if (cr0_ & PE) interruptThroughGate(number, source, hasError, error);
    else {
        if (number * 4u + 3 > idt_.limit) fault(PROTECTION_FAULT);
        push<uint16_t>(flags());
        push<uint16_t>(segments_[CS].selector);
        push<uint16_t>(ip());
        control_ &= ~(IF | TF | RF);
        const uint32_t vector = systemLoad32(idt_.base + number * 4);
        setRealSegment(CS, vector >> 16);
        setIp(vector & 0xffff);
    }
    isExternal_ = false;
    release();
    halted_ = false;
    updateAttention();
}
void Cpu::interruptThroughGate(uint8_t number, Source source, bool hasError, uint32_t error) {
    const uint32_t place = number * 8 + 2;
    if (number * 8u + 7 > idt_.limit) fault(PROTECTION_FAULT, place);
    const uint32_t gateLow = systemLoad32(idt_.base + number * 8), gateHigh = systemLoad32(idt_.base + number * 8 + 4);
    const uint8_t type = gateHigh >> 8 & 31;
    if (type != TASK_GATE && (type & 0x17) != 6 && (type & 0x17) != 7) fault(PROTECTION_FAULT, place);
    if (source == Source::Program && levelOf(gateHigh) < level_) fault(PROTECTION_FAULT, place);
    if (!(gateHigh & kPresent)) fault(NOT_PRESENT, place);
    const uint16_t selector = gateLow >> 16;
    uint32_t low, high;
    if (type == TASK_GATE) {
        if (selector & 4) fault(INVALID_TSS, errorOf(selector));
        requireDescriptor(selector, low, high);
        if (high & kNoSystem || (typeOf(high) != TASK_16 && typeOf(high) != TASK_32)) fault(PROTECTION_FAULT, errorOf(selector));
        if (!(high & kPresent)) fault(NOT_PRESENT, errorOf(selector));
        switchTask(selector, low, high, Switch::Call, hasError, error);
        return;
    }
    const bool isWide = type & 8;
    const uint32_t offset = (gateLow & 0xffff) | (isWide ? gateHigh & 0xffff0000u : 0);
    if (isNull(selector)) fault(PROTECTION_FAULT);
    requireDescriptor(selector, low, high);
    const uint8_t level = levelOf(high);
    if (!isCode(high) || level > level_) fault(PROTECTION_FAULT, errorOf(selector));
    if (!(high & kPresent)) fault(NOT_PRESENT, errorOf(selector));
    const bool wasVirtual = isVirtual(), isInner = !isConforming(high) && level < level_;
    if (wasVirtual && (!isInner || level != 0)) fault(PROTECTION_FAULT, errorOf(selector));
    // An instruction that starts again does not stop at the same breakpoint
    const bool isFault = source == Source::Exception && number != DEBUG_TRAP && number != DOUBLE_FAULT;
    const uint32_t oldFlags = flags() | (isFault ? RF : 0), oldIp = ip();
    const uint16_t oldCode = segments_[CS].selector;
    prefix_.wide = isWide;
    if (isInner) {
        const uint32_t oldPointer = r_[SP];
        const uint16_t oldStack = segments_[SS].selector;
        uint16_t stack;
        uint32_t pointer;
        readTaskStack(level, stack, pointer);
        control_ &= ~VM;
        updateLevel(level);
        loadStack(stack, level, INVALID_TSS);
        setStack(pointer);
        if (wasVirtual) for (uint8_t index : {GS, FS, DS, ES}) pushWord(segments_[index].selector);
        pushWord(oldStack);
        pushWord(oldPointer);
    }
    pushWord(oldFlags);
    pushWord(oldCode);
    pushWord(oldIp);
    if (hasError) pushWord(error);
    enterCode(selector, low, high, isInner ? level : level_);
    jumpTo(offset);
    if (wasVirtual) for (uint8_t index : {GS, FS, DS, ES}) { segments_[index] = {0, 0, 0, 0}; updateLimits(index); }
    control_ &= ~(TF | NT | VM | RF | (type & 1 ? 0 : IF));
}

// ---- Tasks ----

void Cpu::switchTask(uint16_t selector, uint32_t low, uint32_t high, Switch kind, bool hasError, uint32_t error) {
    const bool isWide = typeOf(high) & 8;
    const Descriptor next{baseOf(low, high), limitOf(low, high), selector, static_cast<uint16_t>((high >> 8 & 0xf0ff) | BUSY)};
    if (next.limit < (isWide ? 0x67u : 0x2bu)) fault(INVALID_TSS, errorOf(selector));
    // First everything of the next task, as this one goes on if that is not possible
    uint32_t values[8], newIp, newFlags, newPages = cr3_;
    uint16_t newSegments[6]{}, newLdt;
    const uint8_t count = isWide ? 6 : 4;
    if (isWide) {
        newPages = systemLoad32(next.base + 0x1c);
        newIp = systemLoad32(next.base + 0x20);
        newFlags = systemLoad32(next.base + 0x24);
        for (int i = 0; i < 8; ++i) values[i] = systemLoad32(next.base + 0x28 + i * 4);
        for (int i = 0; i < count; ++i) newSegments[i] = systemLoad16(next.base + 0x48 + i * 4);
        newLdt = systemLoad16(next.base + 0x60);
    } else {
        newIp = systemLoad16(next.base + 0x0e);
        newFlags = systemLoad16(next.base + 0x10);
        for (int i = 0; i < 8; ++i) values[i] = 0xffff0000u | systemLoad16(next.base + 0x12 + i * 2);
        for (int i = 0; i < count; ++i) newSegments[i] = systemLoad16(next.base + 0x22 + i * 2);
        newLdt = systemLoad16(next.base + 0x2a);
    }
    // This task
    const uint32_t oldFlags = flags() & ~(kind == Switch::Return ? NT : 0u), old = task_.base;
    if (task_.access & 8) {
        systemSave32(old + 0x20, ip());
        systemSave32(old + 0x24, oldFlags);
        for (int i = 0; i < 8; ++i) systemSave32(old + 0x28 + i * 4, r_[i]);
        for (int i = 0; i < 6; ++i) systemSave16(old + 0x48 + i * 4, segments_[i].selector);
    } else {
        systemSave16(old + 0x0e, ip());
        systemSave16(old + 0x10, oldFlags);
        for (int i = 0; i < 8; ++i) systemSave16(old + 0x12 + i * 2, r_[i]);
        for (int i = 0; i < 4; ++i) systemSave16(old + 0x22 + i * 2, segments_[i].selector);
    }
    const auto setBusy = [&](uint16_t task, bool isBusy) {
        const uint32_t address = gdt_.base + (task & ~7) + 5;
        const uint8_t access = systemLoad8(address);
        systemSave8(address, isBusy ? access | BUSY : access & ~BUSY);
    };
    if (kind != Switch::Call) setBusy(task_.selector, false);
    if (kind != Switch::Return) setBusy(selector, true);
    if (kind == Switch::Call) systemSave16(next.base, task_.selector);

    // From here on, faults belong to the next task
    release();
    task_ = next;
    cr0_ |= TS;
    if (isWide && cr0_ & PG) { cr3_ = newPages; forgetTranslations(); forgetWindows(); }
    for (int i = 0; i < 8; ++i) r_[i] = values[i];
    setFlags(newFlags | (kind == Switch::Call ? NT : 0u));
    debug_[7] &= ~0x155u;
    const bool nowVirtual = control_ & VM;
    updateLevel(nowVirtual ? 3 : newSegments[CS] & 3);
    for (int i = 0; i < 6; ++i) { segments_[i] = {0, 0, newSegments[i], 0}; updateLimits(i); }
    setIp(newIp);
    start_ = newIp;
    ldt_ = {0, 0, newLdt, 0};
    if (!isNull(newLdt)) {
        if (newLdt & 4) fault(INVALID_TSS, errorOf(newLdt));
        requireDescriptor(newLdt, low, high, INVALID_TSS);
        if (high & kNoSystem || typeOf(high) != LDT || !(high & kPresent)) fault(INVALID_TSS, errorOf(newLdt));
        ldt_ = {baseOf(low, high), limitOf(low, high), newLdt, static_cast<uint16_t>(high >> 8 & 0xf0ff)};
    }
    if (nowVirtual) for (int i = 0; i < 6; ++i) setRealSegment(i, newSegments[i]);
    else {
        const uint16_t code = newSegments[CS];
        if (isNull(code)) fault(INVALID_TSS, errorOf(code));
        requireDescriptor(code, low, high, INVALID_TSS);
        if (!isCode(high) || (isConforming(high) ? levelOf(high) > (code & 3) : levelOf(high) != (code & 3))) fault(INVALID_TSS, errorOf(code));
        if (!(high & kPresent)) fault(NOT_PRESENT, errorOf(code));
        loadStack(newSegments[SS], level_, INVALID_TSS);
        for (uint8_t index : {ES, DS, FS, GS}) loadSegment(index, newSegments[index], INVALID_TSS);
        enterCode(code, low, high, level_);
    }
    if (hasError) { if (isWide) push<uint32_t>(error); else push<uint16_t>(error); }
    jumpTo(newIp);
}

// ---- Instructions for systems ----

void Cpu::requireIopl() { if ((cr0_ & PE) && level_ > privilege()) fault(PROTECTION_FAULT); }
void Cpu::requirePort(uint16_t port, uint32_t size) {
    if (!(cr0_ & PE) || (level_ <= privilege() && !isVirtual())) return;
    // A map in the task says which ones are allowed
    if (!(task_.access & 8) || task_.limit < 0x67) fault(PROTECTION_FAULT);
    const uint32_t offset = systemLoad16(task_.base + 0x66) + (port >> 3);
    if (offset + 1 > task_.limit) fault(PROTECTION_FAULT);
    if (systemLoad16(task_.base + offset) >> (port & 7) & ((1 << size) - 1)) fault(PROTECTION_FAULT);
}
void Cpu::halt() {
    if (level_ != 0) fault(PROTECTION_FAULT);
    halted_ = true;
    updateAttention();
}
// There is none. Systems find that out, and some have programs that do its work.
void Cpu::coprocessor(uint8_t opcode) {
    if (opcode == 0x9b) { // WAIT
        if ((cr0_ & (TS | 2)) == (TS | 2)) fault(NO_COPROCESSOR);
        return;
    }
    if (cr0_ & (EM | TS)) fault(NO_COPROCESSOR);
    decode();
    const uint8_t operation = modrm_ >> 3 & 7;
    if (opcode == 0xdf && modrm_ == 0xe0) setReg<uint16_t>(AX, 0xffff);
    else if (modrm_ < 0xc0 && operation == 7 && (opcode == 0xd9 || opcode == 0xdd)) writeOperand<uint16_t>(0xffff);
}

// Only some instructions that change something in the memory may lock it
void Cpu::checkLock(uint8_t opcode) {
    const uint32_t before = ip();
    uint8_t second = opcode == 0x0f ? fetch8() : 0;
    const uint8_t modrm = fetch8(), operation = modrm >> 3 & 7;
    setIp(before);
    bool isAllowed = false;
    if (opcode == 0x0f) isAllowed = second == 0xab || second == 0xb3 || second == 0xbb || (second & 0xfe) == 0xb0 || (second & 0xfe) == 0xc0 || (second == 0xba && operation > 4);
    else if (opcode < 0x38) isAllowed = (opcode & 7) < 2;
    else switch (opcode) {
        case 0x80: case 0x81: case 0x82: case 0x83: isAllowed = operation != 7; break;
        case 0x86: case 0x87: isAllowed = true; break;
        case 0xf6: case 0xf7: isAllowed = operation == 2 || operation == 3; break;
        case 0xfe: case 0xff: isAllowed = operation < 2; break;
        default: break;
    }
    if (!isAllowed || modrm >= 0xc0) invalid();
}

void Cpu::setControl(uint8_t index, uint32_t value) {
    if (index == 0) {
        if ((value & (PE | PG)) == PG) fault(PROTECTION_FAULT);
        const uint32_t changed = cr0_ ^ value;
        cr0_ = value & (PG | 0x1f);
        if (changed & (PE | PG)) { forgetTranslations(); forgetWindows(); updateLevel(0); }
    } else if (index == 2) cr2_ = value;
    else if (index == 3) { cr3_ = value; forgetTranslations(); forgetWindows(); }
    else invalid();
}
// MOV with control, debug and test registers. The breakpoints have no effect.
void Cpu::moveSpecial(uint8_t opcode) {
    modrm_ = fetch8();
    const uint8_t index = modrm_ >> 3 & 7;
    uint32_t &value = r_[modrm_ & 7];
    if (opcode < 0x24 && !(opcode & 1) && index != 0 && index != 2 && index != 3) invalid();
    if (cr0_ & PE && level_ != 0) fault(PROTECTION_FAULT);
    switch (opcode) {
        case 0x20: value = index == 0 ? cr0_ | 0x10 : index == 2 ? cr2_ : cr3_; break;
        case 0x22: setControl(index, value); break;
        case 0x21: value = debug_[index] | (index == 6 ? 0xffff1ff0u : index == 7 ? 0x400u : 0); break;
        case 0x23: debug_[index] = value; break;
        case 0x24: value = 0; break;
        default: break;
    }
}

bool Cpu::isVisible(uint16_t selector, uint32_t high) const {
    return (isCode(high) && isConforming(high)) || (levelOf(high) >= level_ && levelOf(high) >= (selector & 3));
}
// VERR and VERW
void Cpu::verify(uint16_t selector, bool isWrite) {
    uint32_t low, high;
    setZero(!isNull(selector) && readDescriptor(selector, low, high) && isVisible(selector, high) && (isWrite ? isWritableData(high) : isReadable(high)));
}
void Cpu::group6() {
    if (!isProtected()) invalid();
    decode();
    const uint8_t operation = modrm_ >> 3 & 7;
    if (operation < 2) { // SLDT, STR
        const uint16_t selector = operation == 0 ? ldt_.selector : task_.selector;
        if (modrm_ >= 0xc0 && prefix_.wide) r_[modrm_ & 7] = selector;
        else writeOperand<uint16_t>(selector);
        return;
    }
    if (operation > 5) invalid();
    const uint16_t selector = readOperand<uint16_t>();
    if (operation > 3) { verify(selector, operation == 5); return; }
    if (level_ != 0) fault(PROTECTION_FAULT);
    uint32_t low, high;
    if (operation == 2) { // LLDT
        if (isNull(selector)) { ldt_ = {0, 0, selector, 0}; return; }
        if (selector & 4) fault(PROTECTION_FAULT, errorOf(selector));
        requireDescriptor(selector, low, high);
        if (high & kNoSystem || typeOf(high) != LDT) fault(PROTECTION_FAULT, errorOf(selector));
        if (!(high & kPresent)) fault(NOT_PRESENT, errorOf(selector));
        ldt_ = {baseOf(low, high), limitOf(low, high), selector, static_cast<uint16_t>(high >> 8 & 0xf0ff)};
    } else { // LTR
        if (isNull(selector)) fault(PROTECTION_FAULT);
        if (selector & 4) fault(PROTECTION_FAULT, errorOf(selector));
        requireDescriptor(selector, low, high);
        if (high & kNoSystem || (typeOf(high) != TASK_16 && typeOf(high) != TASK_32)) fault(PROTECTION_FAULT, errorOf(selector));
        if (!(high & kPresent)) fault(NOT_PRESENT, errorOf(selector));
        systemSave8(gdt_.base + (selector & ~7) + 5, high >> 8 | BUSY);
        task_ = {baseOf(low, high), limitOf(low, high), selector, static_cast<uint16_t>((high >> 8 & 0xf0ff) | BUSY)};
    }
}
void Cpu::group7() {
    decode();
    const uint8_t operation = modrm_ >> 3 & 7;
    const uint32_t next = prefix_.wideAddress ? offset_ + 2 : (offset_ + 2) & 0xffff;
    if (operation < 4 && modrm_ >= 0xc0) invalid();
    switch (operation) {
        case 0: case 1: { // SGDT, SIDT
            const Table &table = operation == 0 ? gdt_ : idt_;
            save<uint16_t>(segment_, offset_, table.limit);
            save<uint32_t>(segment_, next, table.base);
            break;
        }
        case 2: case 3: { // LGDT, LIDT
            if (level_ != 0) fault(PROTECTION_FAULT);
            const uint16_t limit = load<uint16_t>(segment_, offset_);
            const uint32_t base = load<uint32_t>(segment_, next) & (prefix_.wide ? ~0u : 0xffffffu);
            (operation == 2 ? gdt_ : idt_) = {base, limit};
            break;
        }
        case 4: // SMSW
            if (modrm_ >= 0xc0 && prefix_.wide) r_[modrm_ & 7] = cr0_ | 0x10;
            else writeOperand<uint16_t>(cr0_ | 0x10);
            break;
        case 6: { // LMSW, which cannot leave the protected mode
            if (level_ != 0) fault(PROTECTION_FAULT);
            const uint16_t value = readOperand<uint16_t>();
            setControl(0, (cr0_ & ~0xeu) | (value & 0xf));
            break;
        }
        default: invalid();
    }
}
// LAR and LSL
void Cpu::inspect(uint8_t opcode) {
    if (!isProtected()) invalid();
    decode();
    const uint16_t selector = readOperand<uint16_t>();
    uint32_t low, high;
    bool isKnown = !isNull(selector) && readDescriptor(selector, low, high) && isVisible(selector, high);
    if (isKnown && !(high & kNoSystem)) {
        const uint8_t type = typeOf(high);
        const bool hasLimit = type == LDT || (type & 5) == 1; // Tasks
        isKnown = hasLimit || (opcode == 2 && (type == CALL_16 || type == TASK_GATE || type == CALL_32));
    }
    setZero(isKnown);
    if (!isKnown) return;
    const uint32_t value = opcode == 2 ? high & 0xffff00 : limitOf(low, high);
    if (prefix_.wide) r_[modrm_ >> 3 & 7] = value;
    else setReg<uint16_t>(modrm_ >> 3 & 7, value);
}

// The others after the byte 0F, and ARPL
void Cpu::executeSystem(uint8_t opcode) {
    switch (opcode) {
        case 0x00: group6(); break;
        case 0x01: group7(); break;
        case 0x02: case 0x03: inspect(opcode); break;
        case 0x06: if (level_ != 0) fault(PROTECTION_FAULT); cr0_ &= ~TS; break; // CLTS
        case 0x20: case 0x21: case 0x22: case 0x23: case 0x24: case 0x26: moveSpecial(opcode); break;
        case 0x63: { // ARPL
            if (!isProtected()) invalid();
            decode();
            const uint16_t value = readOperand<uint16_t>(), level = r_[modrm_ >> 3 & 7] & 3;
            const bool isLower = (value & 3) < level;
            setZero(isLower);
            if (isLower) writeOperand<uint16_t>((value & ~3) | level);
            break;
        }
        case 0xff: // Not an instruction of an 80386. The BIOS uses it, see machine.cpp.
            if (segments_[CS].base == kBiosSegment << 4) { bus_.bios(fetch8()); break; }
            invalid();
        default: invalid();
    }
}
}
