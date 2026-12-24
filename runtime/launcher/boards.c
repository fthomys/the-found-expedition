#include "boards.h"

#include <math.h>
#include <string.h>

/* Pixels of the stage. The lantern stands in front of the lower edge, so the rack ends above it. */
enum {
    MIDDLE = 1160, WIDE = 1290, HIGH = 80, PITCH = 88, TOP = 158, LAMP_TOP = 782,
    HEAD_TOP = 26, HEAD_W = 760, HEAD_H = 114, TEXT_PITCH = 74, PADDING = 24,
    PHOTO_W = 292, PHOTO_H = 342, PHOTO_PITCH = 322, PHOTO_TOP = 170,
    BELOW_PHOTOS = PHOTO_TOP + PHOTO_H + 14,
    SIGN_X = 232, SIGN_W = 430, SIGN_H = 88, SIGN_TOP = 142, SIGN_PITCH = 92, BACK_MIDDLE = 926
};
enum { HEAD, ROWS, PHOTOS = ROWS + 12, HINT = PHOTOS + 4, SIGNS, BACK = SIGNS + 10, BOARDS };
enum { MOST_SAID = 6 };

typedef enum { KIND_NONE, KIND_HEAD, KIND_OPTION, KIND_KEYS, KIND_LINK, KIND_ACTION, KIND_TEXT, KIND_PHOTO, KIND_HINT, KIND_SIGN, KIND_BACK } Kind;

/* All that is on a board, so that it can still be drawn when the page has gone on. */
typedef struct {
    Kind kind;
    char label[200], value[100], note[200];
    UiInk ink;
    BoardPart tool;
    int at, steps, said;
    bool faded, shown;
    float developed;            /* of a photo */
    struct { UiFont font; UiInk ink; char text[440]; } lines[MOST_SAID];
} Face;

typedef struct {
    float at, speed;
} Spring;

typedef struct {
    Face face, before;
    float w, h, top, x;         /* where it hangs when it is at rest: its upper edge and its middle */
    Spring drop, sway, turn, tilt, near, swing;     /* `swing` is the tool's */
    float ropes;                /* how far from the middle they are, 0 for none */
    int above;                  /* the board they come from, -1 for the sky */
    float nails;                /* where on a sign the post is behind it */
    float turning;              /* how much of turning over is behind it: 1 is all, below 0 it waits */
    int way;                    /* that it turns over */
    float gone;                 /* 1 is folded away */
    bool there, used;
} Board;

static Board boards[BOARDS];
static struct {
    char title[200];
    float passed, y;            /* where the next plank goes */
    float flicker;
    int rows, signs, last;      /* `last` is the plank above, or -1 */
    bool turned, fresh, photos;
    int shown, asked;           /* the sign of the open page and the one a key or a shoulder button leads to, or -1 */
    Face text;
} rack;

static float smooth(float t)
{
    t = SDL_clamp(t, 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

/* The same for the same number, from -1 to 1. */
static float odd(int number)
{
    const float x = sinf(number * 127.1f + 3.7f) * 43758.547f;

    return 2 * (x - floorf(x)) - 1;
}

static void follow(Spring *spring, float goal, float pull, float brake)
{
    float left = rack.passed;

    if (left < 0) {
        *spring = (Spring){ goal, 0 };
        return;
    }
    while (left > 0) {
        const float step = SDL_min(left, 1 / 240.0f);

        spring->speed += (pull * (goal - spring->at) - brake * spring->speed) * step;
        spring->at += spring->speed * step;
        left -= step;
    }
    if (fabsf(goal - spring->at) < 0.002f && fabsf(spring->speed) < 0.02f)
        *spring = (Spring){ goal, 0 };
    else
        ui_stir();
}

/* The light on the wood: the moon's everywhere, the lantern's from below, and a little around the pointer. */
typedef struct {
    bool lamp;
    float light, extra;
} Light;

static SDL_FColor lit(float x, float y, const void *of)
{
    const Light *light = of;
    const SDL_FPoint pointer = ui_pointer();
    const float dx = x - 1190, dy = y - 1000, px = x - pointer.x, py = y - pointer.y;
    float k;

    if (light->lamp)
        k = (0.20f + 0.62f / (1 + (dx * dx + 1.5f * dy * dy) / 360000)) * rack.flicker + light->extra
            + 0.20f / (1 + (px * px + py * py) / 26000);
    else
        k = 0.75f + 0.4f * light->extra;
    k *= light->light;
    return (SDL_FColor){ k, k, k, 1 };
}

/* A part of the sheet, turned round from left to right when `w` is below 0. */
static void wood(BoardPart part, float x, float y, float w, float h, float light, float extra)
{
    const short *box = board_parts[part];
    const int across = SDL_clamp((int)(fabsf(w) / 90), 1, 16);

    for (int lamp = 0; lamp < 2; lamp++) {
        const Light with = { lamp, light, extra };
        const SDL_FRect at = {
            box[0] / (float)BOARDS_W, (box[1] / (float)BOARDS_H + lamp) / 2, box[2] / (float)BOARDS_W, box[3] / (2.0f * BOARDS_H)
        };

        ui_shaded(SHEET_BOARDS, &at, &(SDL_FRect){ x, y, w, h }, across, 2, lit, &with);
    }
}

/* The rope is drawn thinner than it is on the sheet, and so is what belongs to it. */
enum { ROPE_WIDTH = 19 };
#define ROPE_SCALE (ROPE_WIDTH / 22.0f)

static void rope(float x0, float y0, float x1, float y1)
{
    enum { WIDTH = ROPE_WIDTH };
    const float length = hypotf(x1 - x0, y1 - y0), nx = (y1 - y0) / length * WIDTH / 2, ny = -(x1 - x0) / length * WIDTH / 2;
    const float corners[8] = { x0 - nx, y0 - ny, x0 + nx, y0 + ny, x1 + nx, y1 + ny, x1 - nx, y1 - ny };
    const short *box = board_parts[BOARD_ROPE];
    const float tile = box[3] * WIDTH / 22.0f;

    if (length < 2)
        return;
    ui_between(corners, 22, length);
    for (float at = 0; at < length; at += tile) {
        const float part = SDL_min(tile, length - at);

        for (int lamp = 0; lamp < 2; lamp++) {
            const Light with = { lamp, 0.85f, 0 };
            const SDL_FRect from = {
                (box[0] + 2.0f) / BOARDS_W, (box[1] / (float)BOARDS_H + lamp) / 2, (box[2] - 4.0f) / BOARDS_W,
                box[3] * part / tile / (2.0f * BOARDS_H)
            };

            ui_shaded(SHEET_BOARDS, &from, &(SDL_FRect){ 0, at, 22, part }, 1, 3, lit, &with);
        }
    }
}

/* Lays what follows on a board: turned round its long axis by `tilt`, round the upright one by `yaw` and in the
 * picture by `turn`, all in degrees, around the height `pivot` of the board. */
static void pose(const Board *board, float tilt, float yaw, float turn, float size, float pivot)
{
    static const float away = 2600, degree = SDL_PI_F / 180;
    const float x = board->x + board->sway.at, y = board->top + board->drop.at + pivot;
    float corners[8];

    for (int i = 0; i < 4; i++) {
        const float px = (i == 1 || i == 2 ? 0.5f : -0.5f) * board->w, py = (i < 2 ? 0 : board->h) - pivot;
        const float deep = py * sinf(tilt * degree) + px * sinf(yaw * degree), near = size * away / (away + deep);
        const float fx = px * cosf(yaw * degree) * near, fy = py * cosf(tilt * degree) * near;

        corners[2 * i] = x + fx * cosf(turn * degree) - fy * sinf(turn * degree);
        corners[2 * i + 1] = y + fx * sinf(turn * degree) + fy * cosf(turn * degree);
    }
    ui_between(corners, board->w, board->h);
}

/* Painted letters, with the dark edge of a brush pressed into the wood. Shrinks to `most`. */
static void paint(UiFont font, float size, float x, float middle, float most, float align, UiInk ink, const char *text)
{
    const float wide = ui_sized(font, size, 0, 0, INK_COUNT, text), fits = wide > most ? size * most / wide : size;

    x -= align * SDL_min(wide, most);
    if (ink != INK_CREAM_FADED)
        ui_sized(font, fits, x + 1, middle + 2.6f, INK_BURNT, text);
    ui_sized(font, fits, x, middle, ink, text);
}

/* By hand on paper. */
static void write_on(const char *text, float size, float x, float middle, float most, UiInk ink)
{
    const float wide = ui_sized(FONT_SMALL, size, 0, 0, INK_COUNT, text);

    ui_sized(FONT_SMALL, wide > most ? size * most / wide : size, x, middle, ink, text);
}

static UiInk paint_of(const Face *face, UiInk ink)
{
    return face->faded ? INK_CREAM_FADED : ink;
}

enum { VALUE = 430, HOLE = 56, CAPTION = 100 };     /* the value with its arrows, and where the ropes and the writing are */

static void draw_option(const Face *face, const UiTouch *touch, float w, float h)
{
    const float centre = w - CAPTION - VALUE / 2.0f, middle = face->steps ? h / 2 - 8 : h / 2;
    const bool before = touch && touch->pointed && touch->x >= centre - VALUE / 2.0f && touch->x < centre;
    const bool after = touch && touch->pointed && touch->x >= centre;

    paint(FONT_ENTRY, 35, CAPTION, h / 2, w - VALUE - 2.5f * CAPTION, 0, paint_of(face, INK_CREAM), face->label);
    paint(FONT_ENTRY, 34, centre, middle, VALUE - 100, 0.5f, paint_of(face, INK_AMBER), face->value);
    if (!face->faded) {
        ui_arrow(centre - VALUE / 2.0f + 17, h / 2 + 2, before ? -27.0f : -21.0f, INK_BURNT);
        ui_arrow(centre + VALUE / 2.0f - 15, h / 2 + 2, after ? 27.0f : 21.0f, INK_BURNT);
    }
    ui_arrow(centre - VALUE / 2.0f + 16, h / 2, before ? -27.0f : -21.0f, paint_of(face, before ? INK_CREAM : INK_AMBER));
    ui_arrow(centre + VALUE / 2.0f - 16, h / 2, after ? 27.0f : 21.0f, paint_of(face, after ? INK_CREAM : INK_AMBER));
    for (int i = 0; i < face->steps; i++)
        ui_dot(centre + (i - (face->steps - 1) / 2.0f) * 19, h - 19, i == face->at ? 5.5f : 3.6f,
               i == face->at && !face->faded ? INK_AMBER : INK_CREAM_FADED);
}

enum { KEY_W = 268, KEY_H = 58, KEY_GAP = 12, KEYS_W = 2 * KEY_W + KEY_GAP };

/* `value` and `note` are the two keys, `at` the one that waits, and with `steps` there is only the second. */
static void draw_keys(const Face *face, const UiTouch *touch, float w, float h, float light, float extra)
{
    const float left = w - CAPTION - KEYS_W + 26;

    paint(FONT_ENTRY, 35, CAPTION, h / 2, left - CAPTION - 30, 0, paint_of(face, INK_CREAM), face->label);
    for (int i = face->steps; i < 2; i++) {
        const float x = left + (float)(i * (KEY_W + KEY_GAP));
        const bool hot = face->at == i || (touch && touch->pointed && touch->x >= x && touch->x < x + KEY_W);

        ui_shadow(x + 6, h / 2 - KEY_H / 2.0f + 8, KEY_W - 12, KEY_H - 8, 0.4f, 10);
        wood(BOARD_HEADER, x, h / 2 - KEY_H / 2.0f, KEY_W, KEY_H, light, extra + (hot ? 0.34f : 0.1f));
        paint(FONT_ENTRY, 30, x + KEY_W / 2.0f, h / 2, KEY_W - 44, 0.5f,
              paint_of(face, face->at == i ? INK_CREAM : INK_AMBER), i ? face->note : face->value);
    }
}

static void draw_link(const Face *face, float w, float h)
{
    const float text = face->tool == BOARD_COUNT ? CAPTION : 192;
    const float label = SDL_min(ui_sized(FONT_ENTRY, 35, 0, 0, INK_COUNT, face->label), 720.0f);

    paint(FONT_ENTRY, 35, text, h / 2, 720, 0, paint_of(face, INK_CREAM), face->label);
    if (face->note[0])
        paint(FONT_TEXT, 29, w - CAPTION, h / 2, w - text - label - CAPTION - 40, 1, paint_of(face, face->ink), face->note);
}

enum { LINE_GAP = 12, HINT_EDGE = 58 };

/* Returns the height of it all, and only that when `draws` is false. */
static float draw_lines(const Face *face, float x, float y, float w, bool draws)
{
    const float start = y;

    for (int i = 0; i < face->said; i++)
        y += ui_paragraph(face->lines[i].font, x, y, w, draws ? face->lines[i].ink : INK_COUNT, face->lines[i].text) + LINE_GAP;
    return y - start - LINE_GAP;
}

static void draw_photo(int number, const Face *face, float w, float h, float light, float extra)
{
    enum { TEXT = 72, ROOM = 206 };

    wood(BOARD_PHOTO_0 + number, 0, 0, w, h, light * 0.9f, extra + 0.15f);
    ui_undeveloped(0.073f * w, 0.0625f * h, 0.854f * w, 0.6675f * h, face->developed);
    write_on(face->label, 27, TEXT, h - 74, ROOM, INK);
    write_on(face->value, 24, TEXT, h - 47, ROOM, INK_PENCIL);
    write_on(face->note, 24, TEXT, h - 23, ROOM, INK_PENCIL);
}

static void draw_nails(const Board *board)
{
    const float x = board->nails;

    wood(BOARD_NAIL, x - 9, 5, 18, 18, 1, 0.1f);
    wood(BOARD_NAIL, x - 7, board->h - 24, 18, 18, 1, 0.1f);
}

/* What is on a board, on the surface that is chosen. */
static void draw_face(const Board *board, const Face *face, const UiTouch *touch, float light, float extra)
{
    const int number = (int)(board - boards);
    const float w = board->w, h = board->h;

    if (face->faded)
        light *= 0.72f;
    switch (face->kind) {
    case KIND_HEAD:
        wood(BOARD_TITLE, 0, 0, w, h, light, extra + 0.12f);
        paint(FONT_PLAY, 62, w / 2, h / 2, w - 130, 0.5f, INK_CREAM, face->label);
        break;
    case KIND_OPTION:
    case KIND_KEYS:
    case KIND_LINK:
        wood(BOARD_PLANK_0 + number % 4, 0, 0, w, h, light, extra);
        if (face->kind == KIND_OPTION)
            draw_option(face, touch, w, h);
        else if (face->kind == KIND_KEYS)
            draw_keys(face, touch, w, h, light, extra);
        else
            draw_link(face, w, h);
        break;
    case KIND_ACTION:
        wood(BOARD_HEADER, 0, 0, w, h, light, extra + 0.16f);
        paint(FONT_HEAD, 46, w / 2, h / 2, w - 130, 0.5f, paint_of(face, INK_AMBER), face->label);
        break;
    case KIND_TEXT:
        for (int i = 0; i * TEXT_PITCH < h - 20; i++)
            wood(BOARD_PLANK_0 + (i + 1) % 4, i % 2 ? 7.0f : -5.0f, (float)(i * TEXT_PITCH), w, TEXT_PITCH + 14, light * 0.86f, extra);
        draw_lines(face, CAPTION, PADDING, w - 2 * CAPTION, true);
        break;
    case KIND_HINT:
        wood(BOARD_HEADER, 0, 0, w, h, light * 0.9f, extra);
        draw_lines(face, HINT_EDGE, (h - draw_lines(face, 0, 0, w - 2 * HINT_EDGE, false)) / 2, w - 2 * HINT_EDGE, true);
        break;
    case KIND_SIGN:
        wood(BOARD_ARROW_0 + number % 4, 0, 0, w, h, light, extra + (face->shown ? 0.34f : 0));
        paint(FONT_ENTRY, 37, 48, h / 2, 280, 0, paint_of(face, face->shown ? INK_AMBER : INK_CREAM), face->label);
        if (face->shown) {
            ui_line(w - 86, h / 2 - 17, w - 52, h / 2 + 17, 9, INK_RING);
            ui_line(w - 53, h / 2 - 18, w - 87, h / 2 + 16, 9, INK_RING);
        }
        draw_nails(board);
        break;
    case KIND_BACK:
        wood(BOARD_ARROW_1, w, 0, -w, h, light, extra + 0.05f);
        paint(FONT_ENTRY, 37, 104, h / 2, 240, 0, paint_of(face, INK_CREAM), face->label);
        ui_button(UI_BACK, w - 50, h / 2);
        draw_nails(board);
        break;
    case KIND_PHOTO:
        draw_photo(number - PHOTOS, face, w, h, light, extra);
        break;
    case KIND_NONE:
        break;
    }
}

static void draw_tool(const Board *board, const Face *face)
{
    enum { SIZE = 92 };

    if (face->kind != KIND_LINK || face->tool == BOARD_COUNT)
        return;
    ui_slip(134, 6, SDL_clamp(board->swing.at, -26.0f, 26.0f), 1);
    ui_shadow(-SIZE / 2 + 18, 18, SIZE - 36, SIZE - 30, 0.34f, 16);
    wood(face->tool, -SIZE / 2.0f, -10, SIZE, SIZE, face->faded ? 0.6f : 1.15f, 0.24f);
}

/* Whether its ropes come from out of the picture. Below the photos they come from the line. */
static bool hangs_free(const Board *board)
{
    return board->ropes && board->above < 0 && !rack.photos;
}

/* The end of a rope from above in its hole, and nails where one runs along behind. */
static void draw_fixings(const Board *board, float light, float extra)
{
    enum { NAIL = 23, EDGE = 17, HOLE_DOWN = 24 };
    const bool last = board->face.kind == KIND_HEAD || board->face.kind == KIND_HINT;

    for (int side = -1; board->ropes && side < 2; side += 2) {
        const float x = board->w / 2 + side * board->ropes;

        if (hangs_free(board))
            wood(BOARD_END, x - 22 * ROPE_SCALE, HOLE_DOWN - 40 * ROPE_SCALE, 44 * ROPE_SCALE, 60 * ROPE_SCALE, light, extra);
        else
            wood(BOARD_NAIL, x - NAIL / 2.0f, EDGE - NAIL / 2.0f, NAIL, NAIL, light, extra + 0.1f);
        if (!last)
            wood(BOARD_NAIL, x - NAIL / 2.0f, board->h - EDGE - NAIL / 2.0f, NAIL, NAIL, light, extra + 0.1f);
    }
}

/* The ropes from out of the picture, each with a knot above the board, for which there is no room above the name. */
static void draw_ropes_above(const Board *board, float yaw, float size, float extra)
{
    enum { KNOT_LOW = 4 };
    const bool knots = board->face.kind != KIND_HEAD;

    if (!hangs_free(board))
        return;
    for (int side = -1; side < 2; side += 2) {
        const float x = board->w / 2 + side * board->ropes;
        SDL_FPoint low;

        /* They do not turn over with the board. */
        pose(board, 0, yaw, board->turn.at, size, 0);
        low = ui_on_stage(x, knots ? -30.0f : 24 - 40 * ROPE_SCALE);
        /* From below, where the strands have to go on into the hole, and a little over them. */
        rope(low.x, low.y + 2, board->x + side * (board->ropes + 5), -30);
        if (!knots)
            continue;
        pose(board, 0, yaw, board->turn.at, size, 0);
        ui_shadow(x - 12, -4, 30, 8, 0.45f, 8);
        wood(BOARD_KNOT, x - 28 * ROPE_SCALE, KNOT_LOW - 80 * ROPE_SCALE, 56 * ROPE_SCALE, 84 * ROPE_SCALE, 0.95f, extra);
    }
}

/* Where a place of a board is on the stage, near enough for what is behind it. */
static SDL_FPoint place_of(const Board *board, float x, float y)
{
    const float turn = board->turn.at * SDL_PI_F / 180, down = y - board->h / 2;

    return (SDL_FPoint){ board->x + board->sway.at + x * cosf(turn) - down * sinf(turn),
                         board->top + board->drop.at + board->h / 2 + x * sinf(turn) + down * cosf(turn) };
}

/* What a board hangs from: the one above it, or one further up when that is too narrow. */
static const Board *holder_of(const Board *board)
{
    const Board *above = board->above < 0 ? NULL : &boards[board->above];

    while (above && fabsf(board->x - above->x) + board->ropes > above->w / 2)
        above = above->above < 0 ? NULL : &boards[above->above];
    return above;
}

/* Down to what hangs from this board, behind both of them, so that neither can get away from its rope. Where
 * that is, is known from the last frame. */
static void draw_ropes_behind(const Board *board)
{
    /* On from the knot, which is seen while the board turns over. */
    for (int side = -1; hangs_free(board) && side < 2; side += 2) {
        const SDL_FPoint high = place_of(board, side * board->ropes, -14), low = place_of(board, side * board->ropes, board->h / 2);

        rope(high.x, high.y, low.x, low.y);
    }
    for (int i = 0; i < SIGNS; i++) {
        const Board *below = &boards[i];

        if (!below->there || !below->ropes || holder_of(below) != board)
            continue;
        for (int side = -1; side < 2; side += 2) {
            const SDL_FPoint high = place_of(board, below->x + side * below->ropes - board->x, board->h / 2);
            const SDL_FPoint low = place_of(below, side * below->ropes, below->h / 2);

            if (low.y > high.y)
                rope(high.x, high.y, low.x, low.y);
        }
    }
}

/* Moves a board on by one frame. What hangs below another one goes along with it, a little late. */
static void move(Board *board, bool near)
{
    const int number = (int)(board - boards);
    const Board *above = board->above < 0 ? NULL : &boards[board->above];
    const float wind = number < SIGNS && ui_moves() ? 1.6f * sinf(ui_now() * 0.8f - number * 0.35f) : 0;

    follow(&board->drop, above ? above->drop.at * 0.9f : 0, 210.0f - 9 * SDL_min(number, 8), 21);
    follow(&board->sway, (above ? above->sway.at * 0.6f : 0) + wind, number < SIGNS ? 90.0f : 130.0f, number < SIGNS ? 9.0f : 15.0f);
    follow(&board->turn, 0, 120, 6);
    follow(&board->tilt, 0, 150, 11);
    follow(&board->near, near, 260, 24);
    follow(&board->swing, SDL_clamp(7 * board->near.at - 0.08f * board->sway.speed + 0.01f * board->drop.speed, -20.0f, 20.0f), 70, 3.4f);
    if (rack.passed < 0) {
        board->turning = 1;
    } else if (board->turning < 1) {
        board->turning = SDL_min(1.0f, board->turning + rack.passed / 0.44f);
        ui_stir();
    }
}

static void draw(const Board *board, const UiTouch *touch)
{
    const float over = 180 * smooth(board->turning);
    const bool turns = board->turning < 1, back = over >= 90;
    const float tilt = turns ? board->way * (back ? over - 180 : over) : board->tilt.at - 96 * board->gone;
    const Face *face = turns && !back ? &board->before : &board->face;
    const float light = 0.5f + 0.5f * cosf(tilt * SDL_PI_F / 180), extra = 0.17f * board->near.at;
    const float yaw = -2.2f * board->near.at * SDL_clamp((ui_pointer().x - board->x) / board->w, -0.5f, 0.5f) * 2;
    const float size = 1 + 0.018f * board->near.at;

    if (fabsf(tilt) > 89 && !turns)
        return;
    draw_ropes_behind(board);
    pose(board, tilt, yaw, board->turn.at, size, turns ? board->h / 2 : 0);
    ui_shadow(14, 16, board->w - (face->kind == KIND_SIGN ? 80 : 28), board->h - 14, 0.32f * light, 20);
    draw_face(board, face, touch, light, extra);
    draw_fixings(board, light, extra);
    if (touch && touch->focused)
        ui_frame(6, 4, board->w - 12, board->h - 8);
    draw_tool(board, face);
    draw_ropes_above(board, yaw, size, extra);
    ui_flat();
}

/* Something else on a board turns it over: at once for a value, one after the other for a page. */
static void change(Board *board, const Face *face)
{
    const Face *old = &board->face;
    const bool other = old->kind != face->kind || strcmp(old->label, face->label) || strcmp(old->value, face->value);

    if (other && board->there && rack.passed >= 0 && face->kind != KIND_TEXT && face->kind != KIND_HINT && face->kind != KIND_SIGN) {
        /* One that is just turning goes on from the side that is seen. */
        if (board->turning >= 0.5f)
            board->before = *old;
        board->turning = rack.turned ? -0.12f * (float)(board - boards) : 0;
        if (rack.turned || !board->way)
            board->way = 1;
    }
    board->face = *face;
}

static Board *take(int number, float x, float top, float w, float h)
{
    Board *board = &boards[number];

    if (!board->there || board->gone > 0 || (number < SIGNS && (board->w != w || board->h != h))) {
        *board = (Board){ .turning = 1, .way = 1 };
        if (rack.passed >= 0) {
            if (number >= SIGNS)
                board->sway.at = -560 - 90 * (float)(number == BACK ? rack.signs : number - SIGNS);
            else if (rack.fresh)
                board->drop.at = -top - h - 220 + 14 * (float)number;     /* in a stack, the last one lowest */
            else
                board->tilt.at = -96;
            board->turn.speed = 26 * odd(number);
        }
    }
    board->used = true;
    board->above = -1;
    board->x = x;
    board->top = top;
    board->w = w;
    board->h = h;
    return board;
}

static UiTouch present(Board *board, Face *face, bool entry)
{
    UiTouch touch = { 0 };

    face->faded = entry && ui_is_disabled();
    if (entry) {
        /* Where it is at rest, so that it does not get away from under the pointer. */
        pose(board, 0, 0, board->turn.at, 1, 0);
        touch = ui_touch(0, 0, board->w, board->h, face->label);
    }
    change(board, face);
    move(board, touch.pointed || touch.focused);
    draw(board, &touch);
    board->there = true;
    return touch;
}

void boards_begin(const char *title)
{
    Face face = { .kind = KIND_HEAD };
    Board *head;

    rack.passed = ui_passed();
    rack.fresh = !boards[HEAD].there;
    rack.turned = !rack.fresh && strcmp(rack.title, title);
    rack.flicker = ui_moves() ? 0.96f + 0.05f * sinf(ui_now() * 9.1f) * sinf(ui_now() * 5.3f + 1) : 0.96f;
    rack.asked = rack.shown + ui_asked(UI_AFTER) - ui_asked(UI_BEFORE);
    if (rack.shown < 0 || rack.asked == rack.shown)
        rack.asked = -1;
    rack.shown = -1;
    rack.rows = rack.signs = 0;
    rack.last = -1;
    rack.y = TOP;
    rack.photos = false;
    SDL_strlcpy(rack.title, title, sizeof rack.title);
    SDL_strlcpy(face.label, title, sizeof face.label);
    head = take(HEAD, MIDDLE, HEAD_TOP, HEAD_W, HEAD_H);
    head->ropes = HEAD_W / 2 - 70;
    present(head, &face, false);
}

/* The next plank below the last one. */
static Board *next_row(float w, float h)
{
    const int number = SDL_min(ROWS + rack.rows, PHOTOS - 1);
    Board *board = take(number, MIDDLE, rack.y, w, h);

    board->ropes = w / 2 - HOLE;
    board->above = rack.last;
    rack.rows++;
    rack.last = number;
    rack.y += h + PITCH - HIGH;
    return board;
}

int boards_option(const char *caption, const char *value, int at, int steps, bool *pointed)
{
    Face face = { .kind = KIND_OPTION, .at = at, .steps = steps <= 12 ? steps : 0 };
    Board *board = next_row(WIDE, HIGH);
    UiTouch touch;
    int step;

    SDL_strlcpy(face.label, caption, sizeof face.label);
    SDL_strlcpy(face.value, value, sizeof face.value);
    touch = present(board, &face, true);
    ui_takes_sides();
    *pointed = touch.pointed || touch.focused;
    step = (touch.clicked && touch.x >= WIDE - CAPTION - VALUE && touch.x < WIDE - CAPTION - VALUE / 2.0f)
           || (touch.focused && ui_key(SDLK_LEFT)) ? -1 : touch.chosen || (touch.focused && ui_key(SDLK_RIGHT));
    if (step) {
        board->way = step;
        board->turn.speed += 14 * step;
    }
    return step;
}

int boards_keys(const char *caption, const char *const keys[2], int waits, bool *pointed)
{
    Face face = { .kind = KIND_KEYS, .at = waits, .steps = !keys[0] };
    const float second = WIDE - CAPTION - KEYS_W + 26 + KEY_W;
    UiTouch touch;

    SDL_strlcpy(face.label, caption, sizeof face.label);
    SDL_strlcpy(face.value, keys[0] ? keys[0] : "", sizeof face.value);
    SDL_strlcpy(face.note, keys[1], sizeof face.note);
    touch = present(next_row(WIDE, HIGH), &face, true);
    ui_takes_sides();
    *pointed = touch.pointed || touch.focused;
    if (!keys[0])
        return touch.chosen ? 1 : -1;
    if (touch.focused && ui_key(SDLK_RIGHT))
        return 1;
    if (touch.focused && ui_key(SDLK_LEFT))
        return 0;
    return !touch.chosen ? -1 : touch.clicked && touch.x >= second;
}

bool boards_link(BoardPart tool, const char *label, const char *note, UiInk ink)
{
    Face face = { .kind = KIND_LINK, .tool = tool, .ink = ink };

    SDL_strlcpy(face.label, label, sizeof face.label);
    SDL_strlcpy(face.note, note ? note : "", sizeof face.note);
    return present(next_row(WIDE, HIGH), &face, true).chosen;
}

bool boards_action(const char *label)
{
    Face face = { .kind = KIND_ACTION };

    SDL_strlcpy(face.label, label, sizeof face.label);
    return present(next_row(HEAD_W, HIGH + 12), &face, true).chosen;
}

void boards_text(void)
{
    rack.text = (Face){ .kind = KIND_TEXT };
}

void boards_say(UiFont font, UiInk ink, const char *text)
{
    if (rack.text.said == MOST_SAID)
        return;
    rack.text.lines[rack.text.said].font = font;
    rack.text.lines[rack.text.said].ink = ink;
    SDL_strlcpy(rack.text.lines[rack.text.said++].text, text, sizeof rack.text.lines[0].text);
}

void boards_text_end(void)
{
    const float high = draw_lines(&rack.text, 0, 0, WIDE - 2 * CAPTION, false) + 2 * PADDING;

    present(next_row(WIDE, ceilf((high - 14) / TEXT_PITCH) * TEXT_PITCH + 14), &rack.text, false);
}

/* The line the photos hang on, down to the right and deepest in the middle. */
static void draw_line(void)
{
    enum { PARTS = 14, FROM = 470, TO = 1850 };
    const Board *below = &boards[boards[ROWS].there ? ROWS : HINT];
    SDL_FPoint before = { 0 };

    for (int i = 0; i <= PARTS; i++) {
        const float t = (float)i / PARTS;
        const SDL_FPoint now = { FROM + t * (TO - FROM), PHOTO_TOP - 26 + 72 * t * (1 - t) + 0.5f * boards[PHOTOS].drop.at };

        if (i)
            rope(before.x, before.y, now.x, now.y);
        before = now;
    }
    for (int side = -1; below->there && side < 2; side += 2)
        if (below->top + below->drop.at > PHOTO_TOP)
            rope(below->x + side * below->ropes, PHOTO_TOP - 22, below->x + side * below->ropes, below->top + below->h / 2 + below->drop.at);
    rack.photos = true;
    ui_flat();
}

bool boards_photo(int number, float developed, bool can_choose, const char *label, const char *line, const char *second)
{
    static const float turns[4] = { -1.6f, 1.1f, -0.7f, 1.8f };
    const float t = (MIDDLE + (number - 1.5f) * PHOTO_PITCH - 470) / 1380;
    Face face = { .kind = KIND_PHOTO, .developed = developed };
    Board *board;
    UiTouch touch;

    if (!number)
        draw_line();
    SDL_strlcpy(face.label, label, sizeof face.label);
    SDL_strlcpy(face.value, line, sizeof face.value);
    SDL_strlcpy(face.note, second, sizeof face.note);
    board = take(PHOTOS + number, MIDDLE + (number - 1.5f) * PHOTO_PITCH, PHOTO_TOP - 40 + 72 * t * (1 - t), PHOTO_W, PHOTO_H);
    board->turn.at += turns[number];
    touch = present(board, &face, can_choose);
    pose(board, 0, 0, board->turn.at, 1, 0);
    for (int side = -1; side < 2; side += 2)
        wood(BOARD_PEG, PHOTO_W / 2 + side * 84 - 13, -16, 26, 66, 1.1f, 0.2f);
    ui_flat();
    board->turn.at -= turns[number];
    if (number == 3) {
        rack.y = BELOW_PHOTOS;
    }
    return touch.chosen;
}

void boards_hint(const char *text)
{
    const float below = rack.y + 8;
    const bool wide = below + 108 < LAMP_TOP;
    const float w = wide ? 900.0f : 540.0f, x = wide ? MIDDLE : 762.0f;
    Face face = { .kind = KIND_HINT, .said = 1, .lines[0] = { wide ? FONT_TEXT : FONT_SMALL, INK_CREAM, "" } };
    Board *board = take(HINT, x, below, w, wide ? 104.0f : 158.0f);

    /* Beside the lantern its left rope is the one of the planks. */
    board->ropes = wide ? w / 2 - 50 : x - (MIDDLE - WIDE / 2.0f + HOLE);
    board->above = rack.last;
    SDL_strlcpy(face.lines[0].text, text, sizeof face.lines[0].text);
    present(board, &face, false);
}

bool boards_sign(const char *label, bool shown)
{
    const int number = SDL_min(rack.signs, BACK - SIGNS - 1);
    const float turn = 1.7f * odd(number + 20), top = SIGN_TOP - 40 + (float)(number * SIGN_PITCH);
    const SDL_FPoint shift = ui_shift(SIGN_X, top);
    Face face = { .kind = KIND_SIGN, .shown = shown };
    const float aside = 9 * odd(number + 40);
    Board *board = take(SIGNS + number, SIGN_X + aside + shift.x, top + shift.y, SIGN_W, SIGN_H);
    bool chosen;

    board->nails = SIGN_W / 2.0f - 4 - aside;
    rack.signs++;
    if (shown)
        rack.shown = number;
    SDL_strlcpy(face.label, label, sizeof face.label);
    board->turn.at += turn;
    chosen = present(board, &face, true).chosen || (number == rack.asked && !ui_is_disabled());
    board->turn.at -= turn;
    return chosen;
}

bool boards_back(const char *label)
{
    const SDL_FPoint shift = ui_shift(SIGN_X, BACK_MIDDLE);
    Face face = { .kind = KIND_BACK };
    Board *board = take(BACK, SIGN_X + shift.x, BACK_MIDDLE - SIGN_H / 2.0f + shift.y, SIGN_W, SIGN_H);

    board->nails = SIGN_W / 2.0f - 4;
    SDL_strlcpy(face.label, label, sizeof face.label);
    return present(board, &face, true).chosen;
}

/* The shoulder buttons beside the page's name, where there is a sign to turn to. */
static void draw_shoulders(void)
{
    const Board *head = &boards[HEAD];

    if (rack.shown < 0 || boards[SIGNS].face.faded)
        return;
    for (int side = -1; side < 2; side += 2) {
        const SDL_FPoint at = place_of(head, side * (head->w / 2 + 48), head->h / 2);

        if (side < 0 ? rack.shown > 0 : rack.shown + 1 < rack.signs)
            ui_button(side < 0 ? UI_BEFORE : UI_AFTER, at.x, at.y);
    }
}

/* What the page no longer has folds up. */
void boards_end(void)
{
    draw_shoulders();
    for (int i = 0; i < BOARDS; i++) {
        Board *board = &boards[i];

        if (board->there && !board->used) {
            board->gone += rack.passed < 0 ? 1 : rack.passed / 0.17f;
            board->there = board->gone < 1;
            if (i >= SIGNS)
                board->sway.at -= rack.passed * 3200;
            if (board->there)
                draw(board, NULL);
            ui_stir();
        }
        board->used = false;
    }
}

void boards_leave(void)
{
    rack.shown = -1;
    rack.passed = ui_passed();
    for (int i = 0; i < BOARDS; i++) {
        Board *board = &boards[i];

        if (!board->there)
            continue;
        if (rack.passed >= 0 && i < SIGNS) {
            board->drop.speed = SDL_min(board->drop.speed, 0.0f) - 30000 * rack.passed;
            board->drop.at += board->drop.speed * rack.passed;
        } else if (rack.passed >= 0) {
            board->sway.speed = SDL_min(board->sway.speed, 0.0f) - 20000 * rack.passed;
            board->sway.at += board->sway.speed * rack.passed;
        }
        board->there = rack.passed >= 0 && board->top + board->h + board->drop.at > -80 && board->sway.at > -700;
        if (board->there)
            draw(board, NULL);
        ui_stir();
    }
}
