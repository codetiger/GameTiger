#include "modgametiger.h"

#include <math.h>
#include <string.h>

#include "py/binary.h"
#include "py/builtin.h"
#include "py/compile.h"
#include "py/objstr.h"
#include "py/runtime.h"
#include "physics.h"
#include "pygame.h"

// Run tools/micropython.sh after adding a name (MP_QSTR_...) to this file

MP_REGISTER_ROOT_POINTER(mp_obj_t gametiger_class);
// Keeps the texts of the music in memory, as they are read while it plays: the
// melody and bass of this round if the game has replaced them, and the latest ones
MP_REGISTER_ROOT_POINTER(mp_obj_t gametiger_music[4]);
// The text of the saved progress
MP_REGISTER_ROOT_POINTER(mp_obj_t gametiger_data);

// Positions can have a fraction, and be far outside of the screen
static int getPosition(mp_obj_t value) {
    const int LIMIT = 4000;
    int position;
    if(mp_obj_is_float(value)) {
        mp_float_t number = mp_obj_get_float(value);
        position = number > -LIMIT && number < LIMIT ? (int)MICROPY_FLOAT_C_FUN(floor)(number) : (number > 0 ? LIMIT : -LIMIT);
    } else
        position = mp_obj_get_int_truncated(value);
    return position < -LIMIT ? -LIMIT : (position > LIMIT ? LIMIT : position);
}

static int getSize(mp_obj_t value) {
    int size = getPosition(value);
    return size < 0 ? 0 : size;
}

// In 1/16 pixels, for shapes that move smoothly
static int getFinePosition(mp_obj_t value) {
    const int LIMIT = 16000;
    const mp_float_t number = mp_obj_get_float(value) * 16;
    // Also catches numbers that are not a number
    return number > -LIMIT ? (number < LIMIT ? (int)number : LIMIT) : -LIMIT;
}

// Images

typedef struct {
    mp_obj_base_t base;
    uint16_t width, height;
    uint16_t pixels[];
} GtImage;

static const mp_obj_type_t imageType;

// Image(rows, colors): each letter in the rows stands for a color of the dict. Dots
// and spaces are transparent.
static mp_obj_t imageMakeNew(const mp_obj_type_t *type, size_t count, size_t keywords, const mp_obj_t *args) {
    mp_arg_check_num(count, keywords, 2, 2, false);
    size_t height, width, length;
    mp_obj_t *rows;
    mp_obj_get_array(args[0], &height, &rows);
    if(!mp_obj_is_type(args[1], &mp_type_dict))
        mp_raise_TypeError(MP_ERROR_TEXT("Image needs a dict with the colors"));
    if(height > 0)
        mp_obj_str_get_data(rows[0], &width);
    if(height == 0 || width == 0 || width > 320 || height > 240)
        mp_raise_ValueError(MP_ERROR_TEXT("An image needs 1 to 320 columns and 1 to 240 rows"));
    GtImage *image = mp_obj_malloc_var(GtImage, pixels, uint16_t, width * height, type);
    image->width = width;
    image->height = height;
    uint16_t *pixel = image->pixels;
    for (size_t y = 0; y < height; y++) {
        const char *row = mp_obj_str_get_data(rows[y], &length);
        if(length != width)
            mp_raise_msg_varg(&mp_type_ValueError, MP_ERROR_TEXT("Row %d of the image has %d letters, not %d"), (int)y + 1, (int)length, (int)width);
        for (size_t x = 0; x < width; x++) {
            if(row[x] == '.' || row[x] == ' ') {
                *pixel++ = PG_TRANSPARENT;
                continue;
            }
            mp_map_elem_t *color = mp_map_lookup(mp_obj_dict_get_map(args[1]), mp_obj_new_str(row + x, 1), MP_MAP_LOOKUP);
            if(color == NULL)
                mp_raise_msg_varg(&mp_type_ValueError, MP_ERROR_TEXT("The image has no color for %c"), row[x]);
            *pixel++ = pgColor(mp_obj_get_int(color->value));
        }
    }
    return MP_OBJ_FROM_PTR(image);
}

static void imageAttr(mp_obj_t self, qstr name, mp_obj_t *result) {
    GtImage *image = MP_OBJ_TO_PTR(self);
    if(result[0] != MP_OBJ_NULL) // Only reading is possible
        return;
    if(name == MP_QSTR_width)
        result[0] = MP_OBJ_NEW_SMALL_INT(image->width);
    else if(name == MP_QSTR_height)
        result[0] = MP_OBJ_NEW_SMALL_INT(image->height);
}

static MP_DEFINE_CONST_OBJ_TYPE(imageType, MP_QSTR_Image, MP_TYPE_FLAG_NONE, make_new, imageMakeNew, attr, imageAttr);

static const GtImage *getImage(mp_obj_t value) {
    if(!mp_obj_is_type(value, &imageType))
        mp_raise_TypeError(MP_ERROR_TEXT("This needs an Image"));
    return MP_OBJ_TO_PTR(value);
}

// Sheet(name): frames from the pictures of the game. They stay in the flash.

typedef struct {
    mp_obj_base_t base;
    const PictureSheet *sheet;
} GtSheet;

static const mp_obj_type_t sheetType;

static mp_obj_t sheetMakeNew(const mp_obj_type_t *type, size_t count, size_t keywords, const mp_obj_t *args) {
    mp_arg_check_num(count, keywords, 1, 1, false);
    const PicturesHeader *pictures = pgPictures();
    const char *name = mp_obj_str_get_str(args[0]);
    if(pictures == NULL)
        mp_raise_ValueError(MP_ERROR_TEXT("This game has no pictures, see tools/pictures.py"));
    const PictureSheet *sheets = (const PictureSheet*)(pictures + 1);
    for (uint32_t i = 0; i < pictures->count; i++)
        if(strncmp(sheets[i].name, name, sizeof(sheets[i].name)) == 0) {
            GtSheet *sheet = mp_obj_malloc(GtSheet, type);
            sheet->sheet = &sheets[i];
            return MP_OBJ_FROM_PTR(sheet);
        }
    mp_raise_msg_varg(&mp_type_ValueError, MP_ERROR_TEXT("There is no picture with the name %s"), name);
}

static void sheetAttr(mp_obj_t self, qstr name, mp_obj_t *result) {
    const PictureSheet *sheet = ((GtSheet*)MP_OBJ_TO_PTR(self))->sheet;
    if(result[0] != MP_OBJ_NULL) // Only reading is possible
        return;
    if(name == MP_QSTR_width)
        result[0] = MP_OBJ_NEW_SMALL_INT(sheet->width);
    else if(name == MP_QSTR_height)
        result[0] = MP_OBJ_NEW_SMALL_INT(sheet->height);
    else if(name == MP_QSTR_frames)
        result[0] = MP_OBJ_NEW_SMALL_INT(sheet->frames);
}

static MP_DEFINE_CONST_OBJ_TYPE(sheetType, MP_QSTR_Sheet, MP_TYPE_FLAG_NONE, make_new, sheetMakeNew, attr, sheetAttr);

static const PictureSheet *getSheet(mp_obj_t value) {
    if(!mp_obj_is_type(value, &sheetType))
        mp_raise_TypeError(MP_ERROR_TEXT("This needs a Sheet"));
    return ((GtSheet*)MP_OBJ_TO_PTR(value))->sheet;
}

// After the last frame, the first one comes again
static int getFrame(const PictureSheet *sheet, mp_obj_t value) {
    const mp_int_t frame = mp_obj_is_float(value) ? getPosition(value) : mp_obj_get_int(value);
    return ((frame % sheet->frames) + sheet->frames) % sheet->frames;
}

// The screen. The first argument of all functions is the screen itself.

static void checkDraw(void) {
    if(!pgCanDraw())
        mp_raise_msg(&mp_type_RuntimeError, MP_ERROR_TEXT("Draw only in on_draw"));
}

static mp_obj_t screenClear(mp_obj_t self, mp_obj_t color) {
    checkDraw();
    pgClear(mp_obj_get_int(color));
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_2(screenClearObj, screenClear);

static mp_obj_t screenFillRect(size_t count, const mp_obj_t *args) {
    checkDraw();
    const int alpha = count > 6 ? getSize(args[6]) : 255;
    pgFillRect(getPosition(args[1]), getPosition(args[2]), getSize(args[3]), getSize(args[4]), mp_obj_get_int(args[5]), alpha > 255 ? 255 : alpha);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(screenFillRectObj, 6, 7, screenFillRect);

static mp_obj_t screenRoundRect(size_t count, const mp_obj_t *args) {
    checkDraw();
    pgRoundRect(getPosition(args[1]), getPosition(args[2]), getSize(args[3]), getSize(args[4]), getSize(args[5]), mp_obj_get_int(args[6]));
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(screenRoundRectObj, 7, 7, screenRoundRect);

// circle(x, y, radius, color), with x and y in the middle
static mp_obj_t screenCircle(size_t count, const mp_obj_t *args) {
    checkDraw();
    const int radius = getSize(args[3]);
    pgRoundRect(getPosition(args[1]) - radius, getPosition(args[2]) - radius, 2 * radius, 2 * radius, radius, mp_obj_get_int(args[4]));
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(screenCircleObj, 5, 5, screenCircle);

// line(x1, y1, x2, y2, width, color)
static mp_obj_t screenLine(size_t count, const mp_obj_t *args) {
    checkDraw();
    pgLine(getFinePosition(args[1]), getFinePosition(args[2]), getFinePosition(args[3]), getFinePosition(args[4]),
        getFinePosition(args[5]), mp_obj_get_int(args[6]));
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(screenLineObj, 7, 7, screenLine);

// ring(x, y, radius, width, color, part), with x and y in the middle, and a part up to 1
static mp_obj_t screenRing(size_t count, const mp_obj_t *args) {
    checkDraw();
    const int part = count > 6 ? (int)(MICROPY_FLOAT_C_FUN(fmin)(MICROPY_FLOAT_C_FUN(fmax)(mp_obj_get_float(args[6]), 0), 1) * 1024) : 1024;
    pgRing(getFinePosition(args[1]), getFinePosition(args[2]), getFinePosition(args[3]), getFinePosition(args[4]), part, mp_obj_get_int(args[5]));
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(screenRingObj, 6, 7, screenRing);

static mp_obj_t screenRect(size_t count, const mp_obj_t *args) {
    checkDraw();
    pgRect(getPosition(args[1]), getPosition(args[2]), getSize(args[3]), getSize(args[4]), mp_obj_get_int(args[5]));
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(screenRectObj, 6, 6, screenRect);

static mp_obj_t screenPixel(size_t count, const mp_obj_t *args) {
    checkDraw();
    pgFillRect(getPosition(args[1]), getPosition(args[2]), 1, 1, mp_obj_get_int(args[3]), 255);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(screenPixelObj, 4, 4, screenPixel);

static const char *getText(mp_obj_t text, size_t *length) {
    if(!mp_obj_is_str(text)) { // For example a number
        vstr_t buffer;
        mp_print_t print;
        vstr_init_print(&buffer, 16, &print);
        mp_obj_print_helper(&print, text, PRINT_STR);
        text = mp_obj_new_str_from_vstr(&buffer);
    }
    return mp_obj_str_get_data(text, length);
}

static int getScale(mp_int_t scale) {
    if(scale < 1 || scale > 8)
        mp_raise_ValueError(MP_ERROR_TEXT("The scale of a text is 1 to 8"));
    return scale;
}

static PgFont getFont(mp_obj_t font) {
    const mp_int_t index = mp_obj_get_int(font);
    if(index < 0 || index >= PG_FONT_COUNT)
        mp_raise_ValueError(MP_ERROR_TEXT("The font is SMALL, NORMAL, LARGE or PIXEL"));
    return index;
}

// The arguments of all functions for texts, after x if there is one
static void drawText(size_t count, const mp_obj_t *args, mp_map_t *named, int x, PgAlign align) {
    enum { TEXT, Y, SCALE, FONT, COLOR, ARGUMENT_COUNT };
    static const mp_arg_t allowed[] = {
        {MP_QSTR_text, MP_ARG_REQUIRED | MP_ARG_OBJ, {.u_obj = MP_OBJ_NULL}},
        {MP_QSTR_y, MP_ARG_REQUIRED | MP_ARG_OBJ, {.u_obj = MP_OBJ_NULL}},
        {MP_QSTR_scale, MP_ARG_INT, {.u_int = 1}},
        {MP_QSTR_font, MP_ARG_KW_ONLY | MP_ARG_OBJ, {.u_rom_obj = MP_ROM_NONE}},
        {MP_QSTR_color, MP_ARG_KW_ONLY | MP_ARG_OBJ, {.u_rom_obj = MP_ROM_NONE}},
    };
    checkDraw();
    mp_arg_val_t values[ARGUMENT_COUNT];
    mp_arg_parse_all(count, args, named, ARGUMENT_COUNT, allowed, values);
    const int scale = getScale(values[SCALE].u_int);
    // The outlined font has no other colors, so a color alone chooses the normal font
    PgFont font = values[COLOR].u_obj == mp_const_none ? PG_FONT_OUTLINED : PG_FONT_NORMAL;
    if(values[FONT].u_obj != mp_const_none)
        font = getFont(values[FONT].u_obj);
    const int color = values[COLOR].u_obj == mp_const_none ? 0xffffff : mp_obj_get_int(values[COLOR].u_obj);
    size_t length;
    const char *text = getText(values[TEXT].u_obj, &length);
    pgText(text, length, x, getPosition(values[Y].u_obj), scale, align, font, color);
}

static mp_obj_t drawTextAt(size_t count, const mp_obj_t *args, mp_map_t *named, PgAlign align) {
    if(count > 5)
        mp_raise_TypeError(MP_ERROR_TEXT("Write font= and color= for these"));
    // Without the screen and x: text, y and the scale
    const mp_obj_t others[] = {args[1], args[3], count > 4 ? args[4] : MP_OBJ_NULL};
    drawText(count - 2, others, named, getPosition(args[2]), align);
    return mp_const_none;
}

static mp_obj_t screenText(size_t count, const mp_obj_t *args, mp_map_t *named) {
    return drawTextAt(count, args, named, PG_LEFT);
}
static MP_DEFINE_CONST_FUN_OBJ_KW(screenTextObj, 4, screenText);

static mp_obj_t screenTextRight(size_t count, const mp_obj_t *args, mp_map_t *named) {
    return drawTextAt(count, args, named, PG_RIGHT);
}
static MP_DEFINE_CONST_FUN_OBJ_KW(screenTextRightObj, 4, screenTextRight);

static mp_obj_t screenTextCenter(size_t count, const mp_obj_t *args, mp_map_t *named) {
    drawText(count - 1, args + 1, named, 160, PG_CENTER);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_KW(screenTextCenterObj, 3, screenTextCenter);

static mp_obj_t screenImage(size_t count, const mp_obj_t *args) {
    checkDraw();
    const GtImage *image = getImage(args[1]);
    pgImage(getPosition(args[2]), getPosition(args[3]), image->width, image->height, image->pixels);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(screenImageObj, 4, 4, screenImage);

// sprite(sheet, frame, x, y, flip=False)
static mp_obj_t screenSprite(size_t count, const mp_obj_t *args) {
    checkDraw();
    const PictureSheet *sheet = getSheet(args[1]);
    pgSheet(sheet, getFrame(sheet, args[2]), getPosition(args[3]), getPosition(args[4]), count > 5 && mp_obj_is_true(args[5]));
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(screenSpriteObj, 5, 6, screenSprite);

// background(sheet, frame, x=0, y=0): repeats the picture over the whole screen
static mp_obj_t screenBackground(size_t count, const mp_obj_t *args) {
    checkDraw();
    const PictureSheet *sheet = getSheet(args[1]);
    const int frame = getFrame(sheet, args[2]);
    int left = count > 3 ? getPosition(args[3]) % sheet->width : 0, top = count > 4 ? getPosition(args[4]) % sheet->height : 0;
    // One more on each side, as the screen can shake
    for (int y = top - sheet->height; y < 240 + 16; y += sheet->height)
        for (int x = left - sheet->width; x < 320 + 16; x += sheet->width)
            pgSheet(sheet, frame, x, y, false);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(screenBackgroundObj, 3, 5, screenBackground);

// images(image, places, x=0, y=0, step=1): draws the image at x + place[0] * step and
// y + place[1] * step, for each of the places
static mp_obj_t screenImages(size_t count, const mp_obj_t *args) {
    checkDraw();
    const GtImage *image = getImage(args[1]);
    size_t placeCount, length;
    mp_obj_t *places, *place;
    mp_obj_get_array(args[2], &placeCount, &places);
    const int x = count > 3 ? getPosition(args[3]) : 0, y = count > 4 ? getPosition(args[4]) : 0;
    const int step = count > 5 ? getPosition(args[5]) : 1;
    for (size_t i = 0; i < placeCount; i++) {
        mp_obj_get_array(places[i], &length, &place);
        if(length < 2)
            mp_raise_ValueError(MP_ERROR_TEXT("Each place needs x and y"));
        pgImage(x + getPosition(place[0]) * step, y + getPosition(place[1]) * step, image->width, image->height, image->pixels);
    }
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(screenImagesObj, 3, 6, screenImages);

// tiles(images, cells, columns, x=0, y=0): draws a board. Each cell is the index of its
// image, which can be None. All images need the same size. With a sheet instead of a
// list, 1 is its first frame, and 0 is empty.
static mp_obj_t screenTiles(size_t count, const mp_obj_t *args) {
    checkDraw();
    size_t imageCount, cellCount;
    mp_obj_t *images = NULL, *items = NULL;
    const PictureSheet *sheet = mp_obj_is_type(args[1], &sheetType) ? getSheet(args[1]) : NULL;
    if(sheet != NULL)
        imageCount = sheet->frames + 1;
    else
        mp_obj_get_array(args[1], &imageCount, &images);
    mp_buffer_info_t bytes;
    if(mp_get_buffer(args[2], &bytes, MP_BUFFER_READ)) {
        if(mp_binary_get_size('@', bytes.typecode, NULL) != 1)
            mp_raise_TypeError(MP_ERROR_TEXT("The cells have to be a list or a bytearray"));
        cellCount = bytes.len;
    } else
        mp_obj_get_array(args[2], &cellCount, &items);
    const int columns = mp_obj_get_int(args[3]);
    if(columns <= 0)
        mp_raise_ValueError(MP_ERROR_TEXT("Tiles need at least one column"));
    const int left = count > 4 ? getPosition(args[4]) : 0, top = count > 5 ? getPosition(args[5]) : 0;
    int width = sheet != NULL ? sheet->width : 0, height = sheet != NULL ? sheet->height : 0;
    for (size_t i = 0; sheet == NULL && i < imageCount; i++) {
        if(images[i] == mp_const_none)
            continue;
        const GtImage *image = getImage(images[i]);
        if(width > 0 && (width != image->width || height != image->height))
            mp_raise_ValueError(MP_ERROR_TEXT("All tiles need the same size"));
        width = image->width;
        height = image->height;
    }
    // Skips the rows above the screen, and leaves out what is next to it. It can shake
    // by up to 16 pixels.
    size_t i = 0;
    int x = 0, y = top;
    if(height > 0 && y < -height - 16) {
        const int rows = (-16 - y) / height - 1;
        y += rows * height;
        i = (size_t)rows * columns;
    }
    for (; i < cellCount && y < 240 + 16; i++) {
        const mp_int_t cell = items == NULL ? ((const uint8_t*)bytes.buf)[i] : mp_obj_get_int(items[i]);
        if(cell < 0 || (size_t)cell >= imageCount)
            mp_raise_msg_varg(&mp_type_IndexError, MP_ERROR_TEXT("There is no image for cell %d"), (int)cell);
        const int cellLeft = left + x * width;
        if(cellLeft + width > -16 && cellLeft < 320 + 16) {
            if(sheet != NULL) {
                if(cell != 0)
                    pgSheet(sheet, cell - 1, cellLeft, y, false);
            } else if(images[cell] != mp_const_none)
                pgImage(cellLeft, y, width, height, ((const GtImage*)MP_OBJ_TO_PTR(images[cell]))->pixels);
        }
        if(++x == columns) {
            x = 0;
            y += height;
        }
    }
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(screenTilesObj, 4, 6, screenTiles);

static const mp_rom_map_elem_t screenTable[] = {
    {MP_ROM_QSTR(MP_QSTR_clear), MP_ROM_PTR(&screenClearObj)},
    {MP_ROM_QSTR(MP_QSTR_fill_rect), MP_ROM_PTR(&screenFillRectObj)},
    {MP_ROM_QSTR(MP_QSTR_rect), MP_ROM_PTR(&screenRectObj)},
    {MP_ROM_QSTR(MP_QSTR_round_rect), MP_ROM_PTR(&screenRoundRectObj)},
    {MP_ROM_QSTR(MP_QSTR_circle), MP_ROM_PTR(&screenCircleObj)},
    {MP_ROM_QSTR(MP_QSTR_line), MP_ROM_PTR(&screenLineObj)},
    {MP_ROM_QSTR(MP_QSTR_ring), MP_ROM_PTR(&screenRingObj)},
    {MP_ROM_QSTR(MP_QSTR_pixel), MP_ROM_PTR(&screenPixelObj)},
    {MP_ROM_QSTR(MP_QSTR_text), MP_ROM_PTR(&screenTextObj)},
    {MP_ROM_QSTR(MP_QSTR_text_right), MP_ROM_PTR(&screenTextRightObj)},
    {MP_ROM_QSTR(MP_QSTR_text_center), MP_ROM_PTR(&screenTextCenterObj)},
    {MP_ROM_QSTR(MP_QSTR_image), MP_ROM_PTR(&screenImageObj)},
    {MP_ROM_QSTR(MP_QSTR_images), MP_ROM_PTR(&screenImagesObj)},
    {MP_ROM_QSTR(MP_QSTR_sprite), MP_ROM_PTR(&screenSpriteObj)},
    {MP_ROM_QSTR(MP_QSTR_background), MP_ROM_PTR(&screenBackgroundObj)},
    {MP_ROM_QSTR(MP_QSTR_tiles), MP_ROM_PTR(&screenTilesObj)},
};
static MP_DEFINE_CONST_DICT(screenDict, screenTable);
static MP_DEFINE_CONST_OBJ_TYPE(screenType, MP_QSTR_Screen, MP_TYPE_FLAG_NONE, locals_dict, &screenDict);
const mp_obj_base_t gtScreen = {&screenType};

// Body(x, y, width, height): something that moves in a World

typedef struct {
    mp_obj_base_t base;
    GtBody body;
} GtBodyObject;

static const mp_obj_type_t bodyType;

static mp_obj_t bodyMakeNew(const mp_obj_type_t *type, size_t count, size_t keywords, const mp_obj_t *args) {
    mp_arg_check_num(count, keywords, 4, 4, false);
    GtBodyObject *object = mp_obj_malloc(GtBodyObject, type);
    object->body = (GtBody){.x = mp_obj_get_float(args[0]), .y = mp_obj_get_float(args[1]),
        .width = mp_obj_get_float(args[2]), .height = mp_obj_get_float(args[3])};
    if(!(object->body.width > 0 && object->body.width <= 320 && object->body.height > 0 && object->body.height <= 320))
        mp_raise_ValueError(MP_ERROR_TEXT("A Body needs a width and height from 1 to 320"));
    return MP_OBJ_FROM_PTR(object);
}

static GtBody *getBody(mp_obj_t value) {
    if(!mp_obj_is_type(value, &bodyType))
        mp_raise_TypeError(MP_ERROR_TEXT("This needs a Body"));
    return &((GtBodyObject*)MP_OBJ_TO_PTR(value))->body;
}

static mp_obj_t bodyTouches(mp_obj_t self, mp_obj_t other) {
    return mp_obj_new_bool(gtTouches(getBody(self), getBody(other)));
}
static MP_DEFINE_CONST_FUN_OBJ_2(bodyTouchesObj, bodyTouches);

static void bodyAttr(mp_obj_t self, qstr name, mp_obj_t *result) {
    GtBody *body = getBody(self);
    float *number = NULL;
    switch(name) {
        case MP_QSTR_x: number = &body->x; break;
        case MP_QSTR_y: number = &body->y; break;
        case MP_QSTR_width: number = &body->width; break;
        case MP_QSTR_height: number = &body->height; break;
        case MP_QSTR_vx: number = &body->vx; break;
        case MP_QSTR_vy: number = &body->vy; break;
        case MP_QSTR_gravity: number = &body->gravity; break;
    }
    if(result[0] == MP_OBJ_NULL) {
        if(number != NULL)
            result[0] = mp_obj_new_float(*number);
        else if(name == MP_QSTR_drop)
            result[0] = mp_obj_new_bool(body->drop);
        else if(name == MP_QSTR_on_ground)
            result[0] = mp_obj_new_bool(body->onGround);
        else if(name == MP_QSTR_on_ceiling)
            result[0] = mp_obj_new_bool(body->onCeiling);
        else if(name == MP_QSTR_on_wall)
            result[0] = MP_OBJ_NEW_SMALL_INT(body->onWall);
        else
            result[1] = MP_OBJ_SENTINEL; // Looks in the table with the functions
    } else if(result[1] != MP_OBJ_NULL) {
        if(number == &body->width || number == &body->height)
            return; // Only reading is possible
        if(number != NULL)
            *number = mp_obj_get_float(result[1]);
        else if(name == MP_QSTR_drop)
            body->drop = mp_obj_is_true(result[1]);
        else
            return;
        result[0] = MP_OBJ_NULL;
    }
}

static const mp_rom_map_elem_t bodyTable[] = {
    {MP_ROM_QSTR(MP_QSTR_touches), MP_ROM_PTR(&bodyTouchesObj)},
};
static MP_DEFINE_CONST_DICT(bodyDict, bodyTable);
static MP_DEFINE_CONST_OBJ_TYPE(bodyType, MP_QSTR_Body, MP_TYPE_FLAG_NONE, make_new, bodyMakeNew, attr, bodyAttr, locals_dict, &bodyDict);

// World(cells, columns, size=16, platforms=(), passable=()): a map with walls. The last
// two are the numbers of cells that are only solid from above, and not at all.

typedef struct {
    mp_obj_base_t base;
    mp_obj_t cells; // Keeps them in memory
    GtMap map;
} GtWorld;

static void readKinds(mp_obj_t list, uint32_t *bits) {
    size_t count;
    mp_obj_t *kinds;
    mp_obj_get_array(list, &count, &kinds);
    for (size_t i = 0; i < count; i++) {
        const mp_int_t kind = mp_obj_get_int(kinds[i]);
        if(kind < 0 || kind > 255)
            mp_raise_ValueError(MP_ERROR_TEXT("Cells are numbers from 0 to 255"));
        bits[kind / 32] |= (uint32_t)1 << (kind % 32);
    }
}

static mp_obj_t worldMakeNew(const mp_obj_type_t *type, size_t count, size_t keywords, const mp_obj_t *args) {
    mp_arg_check_num(count, keywords, 2, 5, false);
    GtWorld *world = mp_obj_malloc(GtWorld, type);
    memset(&world->map, 0, sizeof(world->map));
    // Others can have more than one byte for each cell
    if(!mp_obj_is_type(args[0], &mp_type_bytearray) && !mp_obj_is_type(args[0], &mp_type_bytes))
        mp_raise_TypeError(MP_ERROR_TEXT("The cells of a World have to be a bytearray"));
    world->cells = args[0];
    world->map.columns = mp_obj_get_int(args[1]);
    world->map.size = count > 2 ? mp_obj_get_int(args[2]) : 16;
    if(world->map.columns <= 0 || world->map.size < 4 || world->map.size > 64)
        mp_raise_ValueError(MP_ERROR_TEXT("A World needs at least one column, and cells of 4 to 64 pixels"));
    if(count > 3)
        readKinds(args[3], world->map.platforms);
    if(count > 4)
        readKinds(args[4], world->map.passable);
    return MP_OBJ_FROM_PTR(world);
}

// The array can have grown and moved since the last time
static const GtMap *getMap(mp_obj_t self) {
    GtWorld *world = MP_OBJ_TO_PTR(self);
    mp_buffer_info_t bytes;
    mp_get_buffer_raise(world->cells, &bytes, MP_BUFFER_READ);
    world->map.cells = bytes.buf;
    world->map.rows = bytes.len / world->map.columns;
    return &world->map;
}

static mp_obj_t worldMove(mp_obj_t self, mp_obj_t body, mp_obj_t ms) {
    gtMove(getMap(self), getBody(body), getPosition(ms));
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_3(worldMoveObj, worldMove);

static mp_obj_t worldIsSolid(mp_obj_t self, mp_obj_t x, mp_obj_t y) {
    return mp_obj_new_bool(gtIsSolid(getMap(self), mp_obj_get_float(x), mp_obj_get_float(y)));
}
static MP_DEFINE_CONST_FUN_OBJ_3(worldIsSolidObj, worldIsSolid);

static const mp_rom_map_elem_t worldTable[] = {
    {MP_ROM_QSTR(MP_QSTR_move), MP_ROM_PTR(&worldMoveObj)},
    {MP_ROM_QSTR(MP_QSTR_is_solid), MP_ROM_PTR(&worldIsSolidObj)},
};
static MP_DEFINE_CONST_DICT(worldDict, worldTable);
static MP_DEFINE_CONST_OBJ_TYPE(worldType, MP_QSTR_World, MP_TYPE_FLAG_NONE, make_new, worldMakeNew, locals_dict, &worldDict);

// The class Game. Built-in functions of a Python class do not get the object, but
// there is only one game anyway.

static mp_obj_t gameSetTickTime(mp_obj_t ms) {
    int time = getPosition(ms);
    if(time < 0)
        mp_raise_ValueError(MP_ERROR_TEXT("The tick time cannot be negative"));
    pgSetTickTime(time);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1(gameSetTickTimeObj, gameSetTickTime);

static mp_obj_t gameWaitForStart(void) {
    pgWaitForStart();
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_0(gameWaitForStartObj, gameWaitForStart);

static mp_obj_t gamePause(void) {
    pgPause();
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_0(gamePauseObj, gamePause);

static int getSound(mp_obj_t value) {
    int sound = mp_obj_get_int(value);
    if(sound < 0 || sound >= PG_SOUND_COUNT)
        mp_raise_ValueError(MP_ERROR_TEXT("There is no such sound"));
    return sound;
}

static mp_obj_t gameGameOver(size_t count, const mp_obj_t *args) {
    size_t length = 9;
    const char *text = count > 0 ? mp_obj_str_get_data(args[0], &length) : "Game Over";
    pgGameOver(text, length, count > 1 ? getSound(args[1]) : PG_SOUND_LOSE);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(gameGameOverObj, 0, 2, gameGameOver);

static mp_obj_t gameGameWon(size_t count, const mp_obj_t *args) {
    size_t length = 7;
    const char *text = count > 0 ? mp_obj_str_get_data(args[0], &length) : "You won";
    pgGameOver(text, length, PG_SOUND_WIN);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(gameGameWonObj, 0, 1, gameGameWon);

static mp_obj_t gameIsPlaying(void) {
    return mp_obj_new_bool(pgIsPlaying());
}
static MP_DEFINE_CONST_FUN_OBJ_0(gameIsPlayingObj, gameIsPlaying);

static mp_obj_t gameIsHeld(mp_obj_t key) {
    int number = mp_obj_get_int(key);
    return mp_obj_new_bool(number >= 0 && number < 8 && pgIsHeld(number));
}
static MP_DEFINE_CONST_FUN_OBJ_1(gameIsHeldObj, gameIsHeld);

static mp_obj_t gameSetKeyRepeat(mp_obj_t delay, mp_obj_t interval) {
    pgSetKeyRepeat(getSize(delay), getSize(interval));
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_2(gameSetKeyRepeatObj, gameSetKeyRepeat);

static mp_obj_t gameSetMusic(size_t count, const mp_obj_t *args) {
    const char *melody = mp_obj_str_get_str(args[0]);
    const char *bass = count > 1 && args[1] != mp_const_none ? mp_obj_str_get_str(args[1]) : NULL;
    // The music of this round goes on until the next one starts
    mp_obj_t *music = MP_STATE_VM(gametiger_music);
    if(music[0] == MP_OBJ_NULL) {
        music[0] = music[2];
        music[1] = music[3];
    }
    music[2] = args[0];
    music[3] = bass != NULL ? args[1] : MP_OBJ_NULL;
    pgSetMusic(melody, bass);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(gameSetMusicObj, 1, 2, gameSetMusic);

static mp_obj_t gameGetScore(mp_obj_t self) {
    return mp_obj_new_int(pgScore());
}
static MP_DEFINE_CONST_FUN_OBJ_1(gameGetScoreObj, gameGetScore);

static mp_obj_t gameSetScore(mp_obj_t self, mp_obj_t score) {
    int value = mp_obj_get_int(score);
    pgSetScore(value < 0 ? 0 : value);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_2(gameSetScoreObj, gameSetScore);

static mp_obj_t gameGetHighScore(mp_obj_t self) {
    return mp_obj_new_int(pgHighScore());
}
static MP_DEFINE_CONST_FUN_OBJ_1(gameGetHighScoreObj, gameGetHighScore);

static mp_obj_t gameGetTickPart(mp_obj_t self) {
    return mp_obj_new_float(pgTickPart());
}
static MP_DEFINE_CONST_FUN_OBJ_1(gameGetTickPartObj, gameGetTickPart);

static mp_obj_t gameGetLevel(mp_obj_t self) {
    return MP_OBJ_NEW_SMALL_INT(pgLevel());
}
static MP_DEFINE_CONST_FUN_OBJ_1(gameGetLevelObj, gameGetLevel);

// burst(x, y, color, count=12, speed=80, gravity=160)
static mp_obj_t gameBurst(size_t count, const mp_obj_t *args) {
    pgBurst(getPosition(args[0]), getPosition(args[1]), mp_obj_get_int(args[2]), count > 3 ? getSize(args[3]) : 12,
        count > 4 ? getSize(args[4]) : 80, count > 5 ? getPosition(args[5]) : 160);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(gameBurstObj, 3, 6, gameBurst);

// shake(strength=4, ms=300)
static mp_obj_t gameShake(size_t count, const mp_obj_t *args) {
    pgShake(count > 0 ? getSize(args[0]) : 4, count > 1 ? getSize(args[1]) : 300);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(gameShakeObj, 0, 2, gameShake);

// Progress is saved as the text that Python shows for it. So it can only have things
// that Python can read again.
static void checkData(mp_obj_t value, int depth) {
    if(depth > 6)
        mp_raise_ValueError(MP_ERROR_TEXT("The data has too many lists in each other"));
    size_t count;
    mp_obj_t *items;
    if(mp_obj_is_type(value, &mp_type_list) || mp_obj_is_type(value, &mp_type_tuple)) {
        mp_obj_get_array(value, &count, &items);
        for (size_t i = 0; i < count; i++)
            checkData(items[i], depth + 1);
    } else if(mp_obj_is_type(value, &mp_type_dict)) {
        const mp_map_t *map = mp_obj_dict_get_map(value);
        for (size_t i = 0; i < map->alloc; i++)
            if(mp_map_slot_is_filled(map, i)) {
                checkData(map->table[i].key, depth + 1);
                checkData(map->table[i].value, depth + 1);
            }
    } else if(mp_obj_is_float(value)) {
        if(!isfinite(mp_obj_get_float(value)))
            mp_raise_ValueError(MP_ERROR_TEXT("This number cannot be saved"));
    } else if(value != mp_const_none && !mp_obj_is_bool(value) && !mp_obj_is_int(value) && !mp_obj_is_str_or_bytes(value)
        && !mp_obj_is_type(value, &mp_type_bytearray))
        mp_raise_msg_varg(&mp_type_TypeError, MP_ERROR_TEXT("Cannot save a %s, only numbers, texts, lists and dicts"), mp_obj_get_type_str(value));
}

static mp_obj_t gameSaveData(mp_obj_t value) {
    checkData(value, 0);
    vstr_t buffer;
    mp_print_t print;
    vstr_init_print(&buffer, 64, &print);
    mp_obj_print_helper(&print, value, PRINT_REPR);
    if(buffer.len >= PG_DATA_SIZE)
        mp_raise_msg_varg(&mp_type_ValueError, MP_ERROR_TEXT("The data is too large: %d of %d letters"), (int)buffer.len, PG_DATA_SIZE - 1);
    size_t length;
    mp_obj_t text = mp_obj_new_str_from_vstr(&buffer);
    const char *data = mp_obj_str_get_data(text, &length);
    pgSaveData(data, length);
    MP_STATE_VM(gametiger_data) = text;
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1(gameSaveDataObj, gameSaveData);

// load_data(default=None)
static mp_obj_t gameLoadData(size_t count, const mp_obj_t *args) {
    const mp_obj_t other = count > 0 ? args[0] : mp_const_none;
    if(MP_STATE_VM(gametiger_data) == MP_OBJ_NULL)
        return other;
    size_t length;
    const char *text = mp_obj_str_get_data(MP_STATE_VM(gametiger_data), &length);
    nlr_buf_t nlr;
    if(nlr_push(&nlr) != 0) {
        // Somebody has changed the file. Other errors are not about it.
        if(!mp_obj_is_subclass_fast(MP_OBJ_FROM_PTR(((mp_obj_base_t*)nlr.ret_val)->type), MP_OBJ_FROM_PTR(&mp_type_Exception))
            || mp_obj_is_type(MP_OBJ_FROM_PTR(nlr.ret_val), &mp_type_MemoryError))
            nlr_jump(nlr.ret_val);
        return other;
    }
    mp_obj_dict_t *names = MP_OBJ_TO_PTR(mp_obj_new_dict(0));
    mp_obj_t value = mp_parse_compile_execute(mp_lexer_new_from_str_len(MP_QSTR_load_data, text, length, 0), MP_PARSE_EVAL_INPUT, names, names);
    nlr_pop();
    return value;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(gameLoadDataObj, 0, 1, gameLoadData);

static const mp_rom_map_elem_t gameTable[] = {
    {MP_ROM_QSTR(MP_QSTR_burst), MP_ROM_PTR(&gameBurstObj)},
    {MP_ROM_QSTR(MP_QSTR_shake), MP_ROM_PTR(&gameShakeObj)},
    {MP_ROM_QSTR(MP_QSTR_save_data), MP_ROM_PTR(&gameSaveDataObj)},
    {MP_ROM_QSTR(MP_QSTR_load_data), MP_ROM_PTR(&gameLoadDataObj)},
    {MP_ROM_QSTR(MP_QSTR_set_tick_time), MP_ROM_PTR(&gameSetTickTimeObj)},
    {MP_ROM_QSTR(MP_QSTR_wait_for_start), MP_ROM_PTR(&gameWaitForStartObj)},
    {MP_ROM_QSTR(MP_QSTR_pause), MP_ROM_PTR(&gamePauseObj)},
    {MP_ROM_QSTR(MP_QSTR_game_over), MP_ROM_PTR(&gameGameOverObj)},
    {MP_ROM_QSTR(MP_QSTR_game_won), MP_ROM_PTR(&gameGameWonObj)},
    {MP_ROM_QSTR(MP_QSTR_is_playing), MP_ROM_PTR(&gameIsPlayingObj)},
    {MP_ROM_QSTR(MP_QSTR_is_held), MP_ROM_PTR(&gameIsHeldObj)},
    {MP_ROM_QSTR(MP_QSTR_set_key_repeat), MP_ROM_PTR(&gameSetKeyRepeatObj)},
    {MP_ROM_QSTR(MP_QSTR_set_music), MP_ROM_PTR(&gameSetMusicObj)},
};
static MP_DEFINE_CONST_DICT(gameDict, gameTable);

void gtRoundStarted(void) {
    MP_STATE_VM(gametiger_music)[0] = MP_STATE_VM(gametiger_music)[1] = MP_OBJ_NULL;
}

// The module

static mp_obj_t gtRun(mp_obj_t type) {
    if(!mp_obj_is_type(type, &mp_type_type))
        mp_raise_TypeError(MP_ERROR_TEXT("run needs the name of your class, without brackets"));
    MP_STATE_VM(gametiger_class) = type;
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1(gtRunObj, gtRun);

static mp_obj_t gtPlaySound(mp_obj_t sound) {
    pgPlaySound(getSound(sound));
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1(gtPlaySoundObj, gtPlaySound);

static mp_obj_t gtRandomInt(mp_obj_t count) {
    int limit = mp_obj_get_int(count);
    if(limit <= 0)
        mp_raise_ValueError(MP_ERROR_TEXT("random_int needs a number above 0"));
    return mp_obj_new_int(pgRandom(limit));
}
static MP_DEFINE_CONST_FUN_OBJ_1(gtRandomIntObj, gtRandomInt);

// lerp(a, b, part): from a (part 0) to b (part 1)
static mp_obj_t gtLerp(mp_obj_t a, mp_obj_t b, mp_obj_t part) {
    const mp_float_t from = mp_obj_get_float(a);
    return mp_obj_new_float(from + (mp_obj_get_float(b) - from) * mp_obj_get_float(part));
}
static MP_DEFINE_CONST_FUN_OBJ_3(gtLerpObj, gtLerp);

// ease(part): also goes from 0 to 1, but starts and stops gently
static mp_obj_t gtEase(mp_obj_t part) {
    const mp_float_t value = mp_obj_get_float(part);
    return mp_obj_new_float(value <= 0 ? 0 : value >= 1 ? 1 : value * value * (3 - 2 * value));
}
static MP_DEFINE_CONST_FUN_OBJ_1(gtEaseObj, gtEase);

// text_width(text, font=None, scale=1)
static mp_obj_t gtTextWidth(size_t count, const mp_obj_t *args) {
    size_t length;
    const PgFont font = count > 1 && args[1] != mp_const_none ? getFont(args[1]) : PG_FONT_OUTLINED;
    const int scale = count > 2 ? getScale(mp_obj_get_int(args[2])) : 1;
    const char *text = getText(args[0], &length);
    return MP_OBJ_NEW_SMALL_INT(pgTextWidth(text, length, scale, font));
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(gtTextWidthObj, 1, 3, gtTextWidth);

static const mp_rom_map_elem_t moduleTable[] = {
    {MP_ROM_QSTR(MP_QSTR_text_width), MP_ROM_PTR(&gtTextWidthObj)},
    {MP_ROM_QSTR(MP_QSTR_lerp), MP_ROM_PTR(&gtLerpObj)},
    {MP_ROM_QSTR(MP_QSTR_ease), MP_ROM_PTR(&gtEaseObj)},
    {MP_ROM_QSTR(MP_QSTR_SMALL), MP_ROM_INT(PG_FONT_SMALL)},
    {MP_ROM_QSTR(MP_QSTR_NORMAL), MP_ROM_INT(PG_FONT_NORMAL)},
    {MP_ROM_QSTR(MP_QSTR_LARGE), MP_ROM_INT(PG_FONT_LARGE)},
    {MP_ROM_QSTR(MP_QSTR_PIXEL), MP_ROM_INT(PG_FONT_PIXEL)},
    {MP_ROM_QSTR(MP_QSTR_Image), MP_ROM_PTR(&imageType)},
    {MP_ROM_QSTR(MP_QSTR_Sheet), MP_ROM_PTR(&sheetType)},
    {MP_ROM_QSTR(MP_QSTR_Body), MP_ROM_PTR(&bodyType)},
    {MP_ROM_QSTR(MP_QSTR_World), MP_ROM_PTR(&worldType)},
    {MP_ROM_QSTR(MP_QSTR_run), MP_ROM_PTR(&gtRunObj)},
    {MP_ROM_QSTR(MP_QSTR_play_sound), MP_ROM_PTR(&gtPlaySoundObj)},
    {MP_ROM_QSTR(MP_QSTR_random_int), MP_ROM_PTR(&gtRandomIntObj)},
    {MP_ROM_QSTR(MP_QSTR_WIDTH), MP_ROM_INT(320)},
    {MP_ROM_QSTR(MP_QSTR_HEIGHT), MP_ROM_INT(240)},
    {MP_ROM_QSTR(MP_QSTR_KEY_UP), MP_ROM_INT(0)},
    {MP_ROM_QSTR(MP_QSTR_KEY_DOWN), MP_ROM_INT(1)},
    {MP_ROM_QSTR(MP_QSTR_KEY_LEFT), MP_ROM_INT(2)},
    {MP_ROM_QSTR(MP_QSTR_KEY_RIGHT), MP_ROM_INT(3)},
    {MP_ROM_QSTR(MP_QSTR_KEY_A), MP_ROM_INT(4)},
    {MP_ROM_QSTR(MP_QSTR_KEY_B), MP_ROM_INT(5)},
    // In the order of the list in pythonscreen.cpp
    {MP_ROM_QSTR(MP_QSTR_SOUND_CLICK), MP_ROM_INT(0)},
    {MP_ROM_QSTR(MP_QSTR_SOUND_SELECT), MP_ROM_INT(1)},
    {MP_ROM_QSTR(MP_QSTR_SOUND_MOVE), MP_ROM_INT(2)},
    {MP_ROM_QSTR(MP_QSTR_SOUND_DROP), MP_ROM_INT(3)},
    {MP_ROM_QSTR(MP_QSTR_SOUND_PICKUP), MP_ROM_INT(4)},
    {MP_ROM_QSTR(MP_QSTR_SOUND_BONUS), MP_ROM_INT(5)},
    {MP_ROM_QSTR(MP_QSTR_SOUND_JUMP), MP_ROM_INT(6)},
    {MP_ROM_QSTR(MP_QSTR_SOUND_HIT), MP_ROM_INT(7)},
    {MP_ROM_QSTR(MP_QSTR_SOUND_EXPLOSION), MP_ROM_INT(8)},
    {MP_ROM_QSTR(MP_QSTR_SOUND_WIN), MP_ROM_INT(PG_SOUND_WIN)},
    {MP_ROM_QSTR(MP_QSTR_SOUND_LOSE), MP_ROM_INT(PG_SOUND_LOSE)},
};
static MP_DEFINE_CONST_DICT(moduleDict, moduleTable);

static mp_obj_t newProperty(mp_const_obj_t getter, mp_const_obj_t setter) {
    mp_obj_t functions[] = {(mp_obj_t)getter, (mp_obj_t)setter};
    return mp_call_function_n_kw(MP_OBJ_FROM_PTR(&mp_type_property), setter == NULL ? 1 : 2, 0, functions);
}

// Not mp_obj_dict_copy, as a copy of a fixed dict cannot grow
static mp_obj_t copyDict(const mp_obj_dict_t *source) {
    mp_obj_t copy = mp_obj_new_dict(source->map.used + 4);
    for (size_t i = 0; i < source->map.used; i++)
        mp_obj_dict_store(copy, source->map.table[i].key, source->map.table[i].value);
    return copy;
}

void gtInit(void) {
    MP_STATE_VM(gametiger_class) = MP_OBJ_NULL;
    for (int i = 0; i < 4; i++)
        MP_STATE_VM(gametiger_music)[i] = MP_OBJ_NULL;
    const char *saved = pgSavedData();
    MP_STATE_VM(gametiger_data) = MP_OBJ_NULL;
    if(saved != NULL)
        MP_STATE_VM(gametiger_data) = mp_obj_new_bytes((const byte*)saved, strlen(saved)); // Can be damaged

    // An ordinary Python class, so that games can have their own __init__ without
    // calling the one of Game
    mp_obj_t members = copyDict(&gameDict);
    mp_obj_dict_store(members, MP_OBJ_NEW_QSTR(MP_QSTR_score), newProperty(MP_OBJ_FROM_PTR(&gameGetScoreObj), MP_OBJ_FROM_PTR(&gameSetScoreObj)));
    mp_obj_dict_store(members, MP_OBJ_NEW_QSTR(MP_QSTR_high_score), newProperty(MP_OBJ_FROM_PTR(&gameGetHighScoreObj), NULL));
    mp_obj_dict_store(members, MP_OBJ_NEW_QSTR(MP_QSTR_tick_part), newProperty(MP_OBJ_FROM_PTR(&gameGetTickPartObj), NULL));
    mp_obj_dict_store(members, MP_OBJ_NEW_QSTR(MP_QSTR_level), newProperty(MP_OBJ_FROM_PTR(&gameGetLevelObj), NULL));
    mp_obj_t type[] = {MP_OBJ_NEW_QSTR(MP_QSTR_Game), mp_const_empty_tuple, members};

    mp_obj_t globals = copyDict(&moduleDict);
    mp_obj_dict_store(globals, MP_OBJ_NEW_QSTR(MP_QSTR_Game), mp_call_function_n_kw(MP_OBJ_FROM_PTR(&mp_type_type), 3, 0, type));
    mp_obj_module_t *module = mp_obj_malloc(mp_obj_module_t, &mp_type_module);
    module->globals = MP_OBJ_TO_PTR(globals);
    mp_obj_dict_store(MP_OBJ_FROM_PTR(&MP_STATE_VM(mp_loaded_modules_dict)), MP_OBJ_NEW_QSTR(MP_QSTR_gametiger), MP_OBJ_FROM_PTR(module));
}
