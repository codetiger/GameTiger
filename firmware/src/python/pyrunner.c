#include "pyrunner.h"

#include <string.h>

#include "py/compile.h"
#include "py/gc.h"
#include "py/runtime.h"
#include "py/stackctrl.h"
#include "modgametiger.h"
#include "pygame.h"

// Of the stack, for the drawing functions and interrupts
#define STACK_RESERVE 2048

char *pyError;
int pyErrorLine;
unsigned int pyLoopCount = 0;
static bool stopped;

MP_REGISTER_ROOT_POINTER(mp_obj_t gametiger_game);

// The module "micropython" needs it, but there is no keyboard to interrupt with
void mp_hal_set_interrupt_char(int character) {
}

#ifdef __arm__
// For the function "round". The one of the C library would take 168 bytes of RAM.
float nearbyintf(float value) {
    if(!(value > -8388608.0f && value < 8388608.0f)) // These have no fraction
        return value;
    int whole = (int)value;
    const float rest = value - whole;
    // Halves go to the even neighbor
    if(rest > 0.5f || (rest == 0.5f && (whole & 1)))
        whole++;
    else if(rest < -0.5f || (rest == -0.5f && (whole & 1)))
        whole--;
    return whole;
}
#endif

void pyPoll(void) {
    if(pgShouldStop()) {
        stopped = true;
        mp_sched_keyboard_interrupt();
    }
}

static void addText(void *data, const char *text, size_t length) {
    size_t used = strlen(pyError), space = PY_ERROR_SIZE - 1 - used;
    memcpy(pyError + used, text, length < space ? length : space);
}

static MP_NOINLINE void describeError(mp_obj_t error) {
    static const mp_print_t print = {NULL, addText};
    if(mp_obj_is_exception_instance(error)) {
        // Three values for each call: file, line and function. The error is in the
        // first one.
        size_t count, *values;
        mp_obj_exception_get_traceback(error, &count, &values);
        if(count >= 3)
            pyErrorLine = values[1];
    }
    mp_obj_print_helper(&print, error, PRINT_EXC);
    // With all calls, for a computer that shows the log
    mp_obj_print_exception(&mp_plat_print, error);
}

static PyResult handleError(void *value) {
    if(stopped)
        return PY_STOPPED;
    memset(pyError, 0, PY_ERROR_SIZE);
    pyErrorLine = 0;
    // The text of an error can come from the script, and have an error as well
    nlr_buf_t nlr;
    if(nlr_push(&nlr) == 0) {
        describeError(MP_OBJ_FROM_PTR(value));
        nlr_pop();
    } else if(stopped)
        return PY_STOPPED;
    return PY_ERROR;
}

void pyStart(void *memory, size_t size, size_t stackSize) {
    int top;
    const size_t stateSize = (sizeof(mp_state_ctx_t) + 15) & ~(size_t)15;
    pyState = memory;
    memset(pyState, 0, sizeof(mp_state_ctx_t));
    mp_stack_set_top(&top);
    mp_stack_set_limit(stackSize - STACK_RESERVE);
    gc_init((uint8_t*)memory + stateSize, (uint8_t*)memory + size);
    mp_init();
    MP_STATE_VM(gametiger_game) = MP_OBJ_NULL;
    stopped = false;
}

void pyEnd(void) {
    mp_deinit();
}

// Reading a script takes several times its size in memory. So it is read in parts of at
// least this length, which end between two statements.
#define PART_SIZE 1000

static bool startsWith(const char *text, const char *end, const char *word) {
    const size_t length = strlen(word);
    if((size_t)(end - text) < length || memcmp(text, word, length) != 0)
        return false;
    const char next = text + length < end ? text[length] : 0;
    return !((next >= 'a' && next <= 'z') || (next >= 'A' && next <= 'Z') || (next >= '0' && next <= '9') || next == '_');
}

// Whether a new statement starts at the start of a line, outside of brackets and texts
static bool isStatement(const char *line, const char *end) {
    static const char *const others[] = {"elif", "else", "except", "finally"};
    if(strchr(" \t\r\n#)]}", *line) != NULL)
        return false;
    for (size_t i = 0; i < MP_ARRAY_SIZE(others); i++)
        if(startsWith(line, end, others[i]))
            return false;
    return true;
}

// Returns the end of the next part, and counts its lines
static const char *findPart(const char *text, const char *end, size_t *lines) {
    const char *position = text;
    int brackets = 0;
    bool isLineStart = true, isDecorated = false;
    *lines = 0;
    while(position < end) {
        if(isLineStart && brackets <= 0 && isStatement(position, end)) {
            if(position - text >= PART_SIZE && !isDecorated)
                return position;
            isDecorated = *position == '@';
        }
        isLineStart = false;
        const char letter = *position++;
        if(letter == '\n') {
            isLineStart = true;
            (*lines)++;
        } else if(letter == '#') {
            while(position < end && *position != '\n')
                position++;
        } else if(letter == '(' || letter == '[' || letter == '{')
            brackets++;
        else if(letter == ')' || letter == ']' || letter == '}')
            brackets--;
        else if(letter == '\\') { // The statement goes on in the next line
            if(position < end && *position == '\r')
                position++;
            if(position < end && *position == '\n') {
                position++;
                (*lines)++;
            }
        } else if(letter == '"' || letter == '\'') {
            const bool isLong = end - position >= 2 && position[0] == letter && position[1] == letter;
            if(isLong)
                position += 2;
            while(position < end) {
                if(!isLong && *position == '\n') // An error, which the parser finds
                    break;
                const char next = *position++;
                if(next == '\n')
                    (*lines)++;
                else if(next == '\\' && position < end) {
                    if(*position++ == '\n')
                        (*lines)++;
                } else if(next == letter && (!isLong || (end - position >= 2 && position[0] == letter && position[1] == letter))) {
                    if(isLong)
                        position += 2;
                    break;
                }
            }
        }
    }
    return end;
}

static MP_NOINLINE void runPart(const char *source, size_t length, size_t line) {
    mp_lexer_t *lexer = mp_lexer_new_from_str_len(MP_QSTR_game, source, length, 0);
    lexer->line += line; // For errors
    lexer->tok_line += line;
    mp_parse_tree_t tree = mp_parse(lexer, MP_PARSE_FILE_INPUT);
    mp_call_function_0(mp_compile(&tree, MP_QSTR_game, false));
}

// The stack is searched for objects, so they must be in functions below the one
// that sets its top
static MP_NOINLINE PyResult load(const char *source, size_t length) {
    nlr_buf_t nlr;
    if(nlr_push(&nlr) != 0)
        return handleError(nlr.ret_val);
    gtInit();
    const char *const end = source + length;
    for (size_t line = 0, count; source < end; line += count) {
        const char *next = findPart(source, end, &count);
        runPart(source, next - source, line);
        source = next;
        // The part before is of no use any more, and gaps in the memory stay small
        gc_collect();
    }
    if(MP_STATE_VM(gametiger_class) == MP_OBJ_NULL)
        mp_raise_msg(&mp_type_Exception, MP_ERROR_TEXT("The script has to end with run and the name of your class in brackets"));
    MP_STATE_VM(gametiger_game) = mp_call_function_0(MP_STATE_VM(gametiger_class));
    nlr_pop();
    return PY_OK;
}

PyResult pyLoad(const char *source, size_t length) {
    int top;
    mp_stack_set_top(&top);
    // Some editors on Windows put this mark in front of the text
    if(length >= 3 && memcmp(source, "\xef\xbb\xbf", 3) == 0) {
        source += 3;
        length -= 3;
    }
    return load(source, length);
}

static MP_NOINLINE PyResult call(PyEvent event, int argument) {
    static const struct { uint16_t name; bool hasArgument; } functions[] = {
        [PY_ON_START] = {MP_QSTR_on_start, false},
        [PY_ON_DRAW] = {MP_QSTR_on_draw, true},
        [PY_ON_TICK] = {MP_QSTR_on_tick, false},
        [PY_ON_UPDATE] = {MP_QSTR_on_update, true},
        [PY_ON_KEY] = {MP_QSTR_on_key, true},
        [PY_ON_KEY_HELD] = {MP_QSTR_on_key_held, true},
        [PY_ON_KEY_RELEASED] = {MP_QSTR_on_key_released, true},
    };
    nlr_buf_t nlr;
    if(nlr_push(&nlr) != 0)
        return handleError(nlr.ret_val);
    mp_obj_t method[3];
    if(event == PY_ON_START || event == PY_ON_DRAW)
        mp_load_method(MP_STATE_VM(gametiger_game), functions[event].name, method);
    else
        mp_load_method_maybe(MP_STATE_VM(gametiger_game), functions[event].name, method);
    if(method[0] != MP_OBJ_NULL) {
        method[2] = event == PY_ON_DRAW ? MP_OBJ_FROM_PTR(&gtScreen) : MP_OBJ_NEW_SMALL_INT(argument);
        mp_call_method_n_kw(functions[event].hasArgument ? 1 : 0, 0, method);
    }
    if(event == PY_ON_START)
        gtRoundStarted();
    nlr_pop();
    return PY_OK;
}

PyResult pyCall(PyEvent event, int argument) {
    int top;
    mp_stack_set_top(&top);
    return call(event, argument);
}

size_t pyCollect(void) {
    int top;
    mp_stack_set_top(&top);
    gc_collect();
    gc_info_t info;
    gc_info(&info);
    return info.used;
}
