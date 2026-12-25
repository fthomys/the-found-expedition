#include "touch.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "controls.h"
#include "gpu/shader_compiler.h"
#include "key_art.h"
#include "settings.h"

typedef enum { AT_RIGHT, AT_LEFT, ABOVE_RIGHT, ABOVE_LEFT } Corner;

typedef struct {
    TouchIcon icon;
    Corner corner;
    float x, y, size;           /* from the corner to its edge, and across, in points of 1/160 inch */
    int act;                    /* of keys.h, or one of the others */
    unsigned places;            /* a bit for each TouchPlace it is there in */
} Button;

enum { ACT_ITEM = KEYS, ACT_HAND, ACT_BACK, ACT_SKIP, ACT_UP, ACT_DOWN, ACT_PAUSE, ACT_AGAIN };

#define IN(place) (1u << TOUCH_##place)
#define LEVEL (IN(WALKS) | IN(LOOKS) | IN(SLINGS) | IN(THROWS) | IN(ON_VINE) | IN(ON_RAFT) | IN(ON_ICE))

/* The large one lies where the thumb rests, the others on an arc around it. */
static const Button buttons[] = {
    { ICON_JUMP, AT_RIGHT, 24, 26, 92, KEY_JUMP, IN(WALKS) | IN(ON_VINE) | IN(ON_ICE) | IN(PLAYS_ATARI) },
    { ICON_STRIKE, AT_RIGHT, 128, 20, 74, KEY_STRIKE, IN(WALKS) | IN(ON_VINE) },
    { ICON_CROUCH, AT_RIGHT, 116, 106, 64, KEY_CROUCH, IN(WALKS) },
    { ICON_RUN, AT_RIGHT, 32, 134, 64, KEY_RUN, IN(WALKS) },
    { ICON_HAND, AT_RIGHT, 214, 26, 60, ACT_HAND, IN(WALKS) },
    { ICON_THROW, AT_RIGHT, 214, 26, 60, ACT_HAND, IN(WALKS) },
    { ICON_SLING, AT_RIGHT, 40, 44, 104, ACT_HAND, IN(SLINGS) },
    { ICON_THROW, AT_RIGHT, 40, 44, 104, ACT_HAND, IN(THROWS) },
    { ICON_ITEM, AT_RIGHT, 188, 104, 54, ACT_ITEM, IN(WALKS) | IN(SLINGS) },
    { ICON_UP, AT_RIGHT, 134, 96, 62, ACT_UP, IN(ON_VINE) },
    { ICON_DOWN, AT_RIGHT, 224, 40, 62, ACT_DOWN, IN(ON_VINE) },
    { ICON_SNEAK, AT_LEFT, 192, 26, 56, KEY_SNEAK, IN(WALKS) },
    { ICON_LOOK, ABOVE_RIGHT, 74, 12, 46, KEY_LOOK, IN(WALKS) | IN(LOOKS) | IN(SLINGS) },
    { ICON_PAUSE, ABOVE_RIGHT, 14, 12, 46, ACT_BACK, LEVEL },
    { ICON_BACK, ABOVE_LEFT, 14, 12, 50, ACT_BACK, IN(IN_MENU) | IN(PLAYS_ATARI) },
    { ICON_AGAIN, ABOVE_RIGHT, 74, 12, 46, ACT_AGAIN, IN(PLAYS_ATARI) },
    { ICON_PAUSE, ABOVE_RIGHT, 14, 12, 46, ACT_PAUSE, IN(PLAYS_ATARI) },
    { ICON_SKIP, ABOVE_RIGHT, 14, 12, 50, ACT_SKIP, IN(NOWHERE) },
};
enum { BUTTONS = SDL_arraysize(buttons), FINGERS = 10, HOLD = 330, OVERLAP = 150, SKIP_SHOWN = 3000, DRAW = 250, FLICK = 4 /* frames */ };
/* Points: the ring of a stick, how far his hands move with the button, and what is no swipe yet. */
static const float ring = 58, pull = 82, still = 10;

typedef enum { FREE, ON_BUTTON, ON_LEFT_STICK, ON_RIGHT_STICK, ON_CAMERA, ON_PAGE } What;

typedef struct {
    SDL_FingerID id;
    What what;
    int button;
    float x, y, from_x, from_y; /* points of the window */
    Uint64 since;
    int before;                 /* the button it slid off, which is held a moment longer */
    Uint64 before_until;
} Finger;

static SDL_Mutex *lock;
static Finger fingers[FINGERS];
static TouchPlace place;
static unsigned can;
static float wide, high;                /* the window, in points */
static bool pressed[BUTTONS];           /* since the game looked last, so that no short tap is lost */
static bool stays[BUTTONS];             /* sneaking and looking around stay on until the next tap */
static float turn_x, turn_y;
static int item_wanted = -1, flicks;
/* The sling and what is thrown: drawn back at least until then, so that a short tap shoots too, and let go after it. */
static Uint64 draws_until;
static bool let_go;
static Uint64 tapped;                   /* when a film was touched last, which shows the way past it */

static float size_of(void)
{
    return (float)setting(SETTING_TOUCH_SIZE) / 100;
}

static bool is_there(int button)
{
    if (!(buttons[button].places & 1u << place))
        return false;
    switch (buttons[button].act) {
    case ACT_HAND:
        return place != TOUCH_WALKS || (buttons[button].icon == ICON_THROW) == ((can & TOUCH_CAN_THROW) != 0);
    case KEY_RUN:
        return (can & TOUCH_CAN_RUN) != 0;
    case ACT_ITEM:
        return (can & TOUCH_CAN_CHANGE_ITEM) != 0;
    case ACT_SKIP:
        return tapped && SDL_GetTicks() - tapped < SKIP_SHOWN;
    default:
        return true;
    }
}

/* The middle of a button, and half of it. */
static float where(int button, float *x, float *y)
{
    const Button *it = &buttons[button];
    const float size = size_of(), half = it->size * size / 2;
    const bool flip = setting(SETTING_TOUCH_FLIP), above = it->corner == ABOVE_RIGHT || it->corner == ABOVE_LEFT;
    bool left = it->corner == AT_LEFT || it->corner == ABOVE_LEFT;

    if (it->act != ACT_BACK && it->act != ACT_SKIP)
        left ^= flip;
    *x = it->x * size + half;
    *y = it->y * size + half;
    if (!left)
        *x = wide - *x;
    if (!above)
        *y = high - *y;
    return half;
}

/* The nearest button, no further away than `best` times its half. */
static int button_at(float x, float y, float best)
{
    int found = -1;

    for (int i = 0; i < (int)BUTTONS; i++) {
        float middle_x, middle_y;
        const float half = where(i, &middle_x, &middle_y), far = hypotf(x - middle_x, y - middle_y) / half;

        if (is_there(i) && far < best) {
            best = far;
            found = i;
        }
    }
    return found;
}

static Finger *finger_of(SDL_FingerID id, What what)
{
    for (int i = 0; i < FINGERS; i++)
        if (fingers[i].what != FREE ? fingers[i].id == id && what == FREE : what != FREE)
            return &fingers[i];
    return NULL;
}

static const Finger *doing(What what, int act)
{
    for (int i = 0; i < FINGERS; i++)
        if (fingers[i].what == what && (what != ON_BUTTON || buttons[fingers[i].button].act == act))
            return &fingers[i];
    return NULL;
}

/* Whether the hand's button draws something back that flies when it is let go. */
static bool hand_shoots(void)
{
    return place == TOUCH_SLINGS || place == TOUCH_THROWS || (place == TOUCH_WALKS && can & TOUCH_CAN_THROW);
}

/* On the side of the stick. */
static bool is_left(float x)
{
    return (x < wide / 2) != (setting(SETTING_TOUCH_FLIP) != 0);
}

static void begin(SDL_FingerID id, float x, float y)
{
    const int button = button_at(x, y, 1.22f);  /* a thumb may miss by a fifth */
    const bool left = is_left(x), level = place >= TOUCH_WALKS;
    What what = ON_PAGE;
    Finger *finger;

    if (button >= 0)
        what = ON_BUTTON;
    else if (level && left && !doing(ON_LEFT_STICK, 0))
        what = ON_LEFT_STICK;
    else if (level && place == TOUCH_ON_RAFT && !left && !doing(ON_RIGHT_STICK, 0))
        what = ON_RIGHT_STICK;
    else if (level)
        what = ON_CAMERA;
    if (!(finger = finger_of(id, what)))
        return;
    *finger = (Finger){ id, what, button, x, y, x, y, SDL_GetTicks() };
    if (what == ON_BUTTON) {
        const int act = buttons[button].act;

        if (act == KEY_SNEAK || act == KEY_LOOK)
            stays[button] = !stays[button];
        else if (act != ACT_ITEM)
            pressed[button] = true;
        if (act == ACT_HAND && hand_shoots()) {
            draws_until = SDL_GetTicks() + DRAW;
            let_go = false;
        }
    }
}

/* A stick that is pushed further than its ring comes along, so that the way back is never long. */
static void drag_ring(Finger *finger)
{
    const float most = ring * size_of() * 1.35f, far = hypotf(finger->x - finger->from_x, finger->y - finger->from_y);

    if (far <= most)
        return;
    finger->from_x += (finger->x - finger->from_x) * (1 - most / far);
    finger->from_y += (finger->y - finger->from_y) * (1 - most / far);
}

static int way_of(const Finger *finger)
{
    const float x = finger->x - finger->from_x, y = finger->y - finger->from_y;

    if (hypotf(x, y) < 2 * still)
        return -1;
    return fabsf(x) > fabsf(y) ? (x > 0 ? 1 : 3) : y < 0 ? 0 : 2;
}

static bool can_slide(int button)
{
    const int act = buttons[button].act;

    return act == KEY_JUMP || act == KEY_STRIKE || act == KEY_CROUCH || act == KEY_RUN;
}

/* Harry's better moves are two or three buttons in quick succession, some of them together, so the thumb may go from one
 * to the next without letting go. */
static void slide(Finger *finger)
{
    const int to = button_at(finger->x, finger->y, 1);

    if (to < 0 || to == finger->button || !can_slide(to) || !can_slide(finger->button))
        return;
    finger->before = finger->button;
    finger->before_until = SDL_GetTicks() + OVERLAP;
    finger->button = to;
    pressed[to] = true;
}

static bool just_left(int button)
{
    for (int i = 0; i < FINGERS; i++)
        if (fingers[i].what == ON_BUTTON && fingers[i].before == button && SDL_GetTicks() < fingers[i].before_until)
            return true;
    return false;
}

static void move(Finger *finger, float x, float y)
{
    /* A swipe over half the screen turns the camera round once by half. */
    const float counts = 2500 / wide * (float)setting(SETTING_TOUCH_CAMERA) / 100;
    const float dx = x - finger->x, dy = y - finger->y;

    finger->x = x;
    finger->y = y;
    if (finger->what == ON_CAMERA) {
        turn_x += dx * counts;
        turn_y += dy * counts;
    } else if (finger->what == ON_LEFT_STICK || finger->what == ON_RIGHT_STICK) {
        drag_ring(finger);
    } else if (finger->what == ON_BUTTON && buttons[finger->button].act == ACT_HAND && hand_shoots()) {
        /* Finer than the camera, as it is for hitting something. */
        turn_x += dx * counts * 0.5f;
        turn_y += dy * counts * 0.5f;
    } else if (finger->what == ON_BUTTON) {
        slide(finger);
    }
}

static void end(Finger *finger, bool cancelled)
{
    if (finger->what == ON_BUTTON && !cancelled) {
        const int act = buttons[finger->button].act;

        if (act == ACT_ITEM) {
            if (SDL_GetTicks() - finger->since < HOLD && way_of(finger) < 0)
                pressed[finger->button] = true;
            else
                item_wanted = way_of(finger);
        } else if (act == ACT_HAND) {
            let_go = hand_shoots();
        }
    }
    finger->what = FREE;
}

bool touch_finger(Uint32 type, SDL_FingerID id, float x, float y, float window_wide, float window_high)
{
    Finger *finger;
    bool page;

    SDL_LockMutex(lock);
    wide = window_wide;
    high = window_high;
    x *= wide;
    y *= high;
    if (type == SDL_EVENT_FINGER_DOWN) {
        if (place == TOUCH_NOWHERE)
            tapped = SDL_GetTicks();
        begin(id, x, y);
    }
    finger = finger_of(id, FREE);
    page = finger && finger->what == ON_PAGE;
    if (finger && type == SDL_EVENT_FINGER_MOTION)
        move(finger, x, y);
    else if (finger && type != SDL_EVENT_FINGER_DOWN)
        end(finger, type == SDL_EVENT_FINGER_CANCELED);
    SDL_UnlockMutex(lock);
    controls_touched();
    return page && type != SDL_EVENT_FINGER_CANCELED;
}

bool touch_event(const SDL_Event *event, SDL_Window *window)
{
    const SDL_TouchFingerEvent *it = &event->tfinger;
    const float density = SDL_GetWindowDisplayScale(window);
    int width, height;

    if (event->type != SDL_EVENT_FINGER_DOWN && event->type != SDL_EVENT_FINGER_MOTION && event->type != SDL_EVENT_FINGER_UP
        && event->type != SDL_EVENT_FINGER_CANCELED)
        return false;
    if (!SDL_GetWindowSizeInPixels(window, &width, &height) || density <= 0)
        return true;
    if (touch_finger(event->type, it->fingerID, it->x, it->y, (float)width / density, (float)height / density))
        controls_tap(it->x * (float)width, it->y * (float)height, event->type == SDL_EVENT_FINGER_UP);
    return true;
}

static void stick_of(const Finger *finger, float *x, float *y)
{
    const float reach = ring * size_of();
    float far;

    *x = *y = 0;
    if (!finger)
        return;
    *x = (finger->x - finger->from_x) / reach;
    *y = -(finger->y - finger->from_y) / reach;
    far = hypotf(*x, *y);
    if (far > 1) {
        *x /= far;
        *y /= far;
    }
}

/* What Harry's hands do: up while the button is held, and where it is moved to. The sling and what is thrown are
 * drawn back with the stick down while it is held, and let go with it up. */
static void take_hand(TouchInput *input)
{
    const Finger *finger = doing(ON_BUTTON, ACT_HAND);
    const float reach = pull * size_of();
    const Uint64 now = SDL_GetTicks();

    /* Let go too early nothing flies, so a short tap waits for him to draw back, but not forever. */
    if (hand_shoots() && (finger || now < draws_until || (let_go && !(can & TOUCH_CAN_LET_GO) && now < draws_until + 1500))) {
        input->right_y = -1;
        return;
    }
    if (let_go)
        flicks = FLICK;
    let_go = false;
    if (flicks > 0) {
        flicks--;
        input->right_y = 1;
    } else if (finger) {
        input->right_x = SDL_clamp((finger->x - finger->from_x) / reach, -1.0f, 1.0f);
        input->right_y = SDL_clamp(1 - 2 * (finger->y - finger->from_y) / reach, -1.0f, 1.0f);
    }
}

/* The hand's button is another one while he aims, and the finger that began it goes on with that one. */
static bool stays_on_button(Finger *finger)
{
    for (int i = 0; i < (int)BUTTONS; i++)
        if (is_there(i) && buttons[i].act == buttons[finger->button].act) {
            finger->button = i;
            return true;
        }
    return false;
}

void touch_take(TouchPlace now, unsigned now_can, TouchInput *input)
{
    memset(input, 0, sizeof *input);
    input->item = -1;
    if (!lock)
        return;
    SDL_LockMutex(lock);
    can = now_can;
    if (now != place) {
        place = now;
        /* What a finger began in a menu means nothing in the level, and the other way round. A thumb on the stick stays, and
         * one that waits there for the start of a race has it from then on. */
        for (int i = 0; i < FINGERS; i++)
            if (fingers[i].what == ON_PAGE && now >= TOUCH_WALKS && is_left(fingers[i].from_x) && !doing(ON_LEFT_STICK, 0))
                fingers[i].what = ON_LEFT_STICK;
            else if (fingers[i].what == ON_PAGE && now == TOUCH_ON_RAFT && !is_left(fingers[i].from_x) && !doing(ON_RIGHT_STICK, 0))
                fingers[i].what = ON_RIGHT_STICK;
            else if (fingers[i].what == ON_PAGE || (fingers[i].what == ON_BUTTON && !stays_on_button(&fingers[i])))
                fingers[i].what = FREE;
        memset(pressed, 0, sizeof pressed);
        for (int i = 0; i < (int)BUTTONS; i++)
            stays[i] &= is_there(i);
    }
    stick_of(doing(ON_LEFT_STICK, 0), &input->left_x, &input->left_y);
    stick_of(doing(ON_RIGHT_STICK, 0), &input->right_x, &input->right_y);
    for (int i = 0; i < (int)BUTTONS; i++) {
        const int act = buttons[i].act;
        const Finger *finger = act == ACT_ITEM ? NULL : doing(ON_BUTTON, act);
        const bool on = is_there(i) && (pressed[i] || stays[i] || just_left(i) || (finger && finger->button == i && act != KEY_SNEAK && act != KEY_LOOK));

        if (!on)
            continue;
        if (act < KEYS)
            input->acts[act] = true;
        input->acts[KEY_ITEM_NEXT] |= act == ACT_ITEM;
        input->back |= act == ACT_BACK;
        input->skip |= act == ACT_SKIP;
        input->pause |= act == ACT_PAUSE;
        input->again |= act == ACT_AGAIN;
        if (act == ACT_UP || act == ACT_DOWN)
            input->right_y = act == ACT_UP ? 1.0f : -1.0f;
    }
    memset(pressed, 0, sizeof pressed);
    if (place == TOUCH_WALKS || place == TOUCH_SLINGS || place == TOUCH_THROWS)
        take_hand(input);
    input->turn_x = turn_x;
    input->turn_y = turn_y;
    turn_x = turn_y = 0;
    input->item = item_wanted;
    item_wanted = -1;
    SDL_UnlockMutex(lock);
}

void touch_release(void)
{
    if (!lock)
        return;
    SDL_LockMutex(lock);
    memset(fingers, 0, sizeof fingers);
    memset(pressed, 0, sizeof pressed);
    memset(stays, 0, sizeof stays);
    draws_until = 0;
    let_go = false;
    SDL_UnlockMutex(lock);
}

/* All pictures lie in one texture, each in a square: the signs, then the ring of a stick and its knob. */
enum { CELL = 320, ACROSS = 5, DOWN = 5, PICTURE_RING = ICONS, PICTURE_KNOB };
_Static_assert((int)PICTURE_KNOB < ACROSS * DOWN, "the texture has too few places");
static uint32_t *pictures;
static SDL_AtomicInt pictures_made;

void touch_make_pictures(const uint32_t *base)
{
    uint32_t *all = calloc(CELL * ACROSS * CELL * DOWN, sizeof *all), *one = malloc(CELL * CELL * sizeof *one);

    if (!lock)
        lock = SDL_CreateMutex();
    for (int i = 0; all && one && base && i <= PICTURE_KNOB; i++) {
        if (i == PICTURE_RING)
            key_art_ring(one, CELL);
        else
            key_art_touch(one, CELL, i == PICTURE_KNOB ? ICONS : (TouchIcon)i, base);
        for (int y = 0; y < CELL; y++)
            memcpy(all + ((i / ACROSS * CELL + y) * ACROSS + i % ACROSS) * CELL, one + y * CELL, CELL * sizeof *one);
    }
    free(one);
    pictures = all;
    SDL_SetAtomicInt(&pictures_made, all && base);
}

typedef struct {
    float at[4];                /* middle and half of it, in clip space */
    float from[4];              /* the cell in the texture */
    float color[4];
} Quad;

static SDL_GPUTexture *texture;
static SDL_GPUSampler *sampler;
static SDL_GPUGraphicsPipeline *pipeline;

static bool prepare(SDL_GPUDevice *device, SDL_GPUCommandBuffer *commands, SDL_Window *window)
{
    const SDL_GPUTextureCreateInfo kind = {
        .type = SDL_GPU_TEXTURETYPE_2D, .format = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM,
        .usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET, .width = CELL * ACROSS, .height = CELL * DOWN,
        .layer_count_or_depth = 1, .num_levels = 3
    };
    const SDL_GPUSamplerCreateInfo smooth = {
        .min_filter = SDL_GPU_FILTER_LINEAR, .mag_filter = SDL_GPU_FILTER_LINEAR, .mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR,
        .address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE, .address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE,
        .max_lod = 2
    };
    const SDL_GPUTransferBufferCreateInfo room = { .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, .size = 4 * kind.width * kind.height };
    const SDL_GPUColorTargetDescription output = {
        .format = SDL_GetGPUSwapchainTextureFormat(device, window),
        .blend_state = {
            .enable_blend = true, .color_blend_op = SDL_GPU_BLENDOP_ADD, .alpha_blend_op = SDL_GPU_BLENDOP_ADD,
            .src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA, .dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
            .src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO, .dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE
        }
    };
    SDL_GPUGraphicsPipelineCreateInfo how = {
        .primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLESTRIP,
        .target_info = { .color_target_descriptions = &output, .num_color_targets = 1 }
    };
    SDL_GPUTransferBuffer *upload;
    SDL_GPUCopyPass *copy;
    void *into;

    if (pipeline || !SDL_GetAtomicInt(&pictures_made))
        return pipeline != NULL;
    SDL_SetAtomicInt(&pictures_made, 0);
    how.vertex_shader = shader_compile(device, SDL_GPU_SHADERSTAGE_VERTEX,
        "#version 450\n"
        "layout(set = 1, binding = 0) uniform Quad { vec4 at, from, color; };\n"
        "layout(location = 0) out vec2 place;\n"
        "layout(location = 1) out vec4 tint;\n"
        "void main() {\n"
        "    vec2 corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1);\n"
        "    place = from.xy + corner * from.zw;\n"
        "    tint = color;\n"
        "    gl_Position = vec4(at.xy + (corner * 2.0 - 1.0) * vec2(at.z, -at.w), 0.0, 1.0);\n"
        "}\n", 0, 1);
    how.fragment_shader = shader_compile(device, SDL_GPU_SHADERSTAGE_FRAGMENT,
        "#version 450\n"
        "layout(set = 2, binding = 0) uniform sampler2D pictures;\n"
        "layout(location = 0) in vec2 place;\n"
        "layout(location = 1) in vec4 tint;\n"
        "layout(location = 0) out vec4 result;\n"
        "void main() { result = texture(pictures, place) * tint; }\n", 1, 0);
    texture = SDL_CreateGPUTexture(device, &kind);
    sampler = SDL_CreateGPUSampler(device, &smooth);
    upload = SDL_CreateGPUTransferBuffer(device, &room);
    if (!how.vertex_shader || !how.fragment_shader || !texture || !sampler || !upload
        || !(into = SDL_MapGPUTransferBuffer(device, upload, false)))
        return false;
    memcpy(into, pictures, room.size);
    SDL_UnmapGPUTransferBuffer(device, upload);
    free(pictures);
    pictures = NULL;
    copy = SDL_BeginGPUCopyPass(commands);
    SDL_UploadToGPUTexture(copy, &(SDL_GPUTextureTransferInfo){ .transfer_buffer = upload },
                           &(SDL_GPUTextureRegion){ .texture = texture, .w = kind.width, .h = kind.height, .d = 1 }, false);
    SDL_EndGPUCopyPass(copy);
    SDL_GenerateMipmapsForGPUTexture(commands, texture);
    SDL_ReleaseGPUTransferBuffer(device, upload);
    pipeline = SDL_CreateGPUGraphicsPipeline(device, &how);
    SDL_ReleaseGPUShader(device, how.vertex_shader);
    SDL_ReleaseGPUShader(device, how.fragment_shader);
    return pipeline != NULL;
}

static void draw_picture(SDL_GPUCommandBuffer *commands, SDL_GPURenderPass *pass, int picture, float x, float y, float half,
                         const float color[4], float alpha)
{
    Quad quad = {
        { 2 * x / wide - 1, 1 - 2 * y / high, 2 * half / wide, 2 * half / high },
        { (float)(picture % ACROSS) / ACROSS, (float)(picture / ACROSS) / DOWN, 1.0f / ACROSS, 1.0f / DOWN },
        { color[0], color[1], color[2], color[3] * alpha }
    };

    SDL_PushGPUVertexUniformData(commands, 0, &quad, sizeof quad);
    SDL_DrawGPUPrimitives(pass, 4, 1, 0, 0);
}

static const float plain[4] = { 1, 1, 1, 1 }, lit[4] = { 1.0f, 0.68f, 0.30f, 1 }, lit_knob[4] = { 6.0f, 3.6f, 1.3f, 1 };

static void draw_stick(SDL_GPUCommandBuffer *commands, SDL_GPURenderPass *pass, const Finger *finger, bool left, float alpha)
{
    const float size = size_of(), reach = ring * size, rest = reach + 34 * size;
    const float x = finger ? finger->from_x : left ? rest : wide - rest, y = finger ? finger->from_y : high - reach - 26 * size;
    float knob_x, knob_y;

    stick_of(finger, &knob_x, &knob_y);
    draw_picture(commands, pass, PICTURE_RING, x, y, reach * 1.08f, plain, finger ? 1 : alpha * 0.8f);
    draw_picture(commands, pass, PICTURE_KNOB, x + knob_x * reach, y - knob_y * reach, reach * 0.46f, finger ? lit_knob : plain,
                 finger ? 1 : alpha);
}

/* Harry's four things around the button, once it is held. */
static void draw_things(SDL_GPUCommandBuffer *commands, SDL_GPURenderPass *pass, const Finger *finger)
{
    static const int icons[4] = { ICON_UP, ICON_RIGHT, ICON_DOWN, ICON_LEFT };
    static const float ways[4][2] = { { 0, -1 }, { 1, 0 }, { 0, 1 }, { -1, 0 } };
    const float size = size_of();
    const int way = way_of(finger);
    float x, y;

    if (SDL_GetTicks() - finger->since < HOLD && way < 0)
        return;
    where(finger->button, &x, &y);
    for (int i = 0; i < 4; i++)
        draw_picture(commands, pass, icons[i], x + ways[i][0] * 58 * size, y + ways[i][1] * 58 * size, 23 * size,
                     i == way ? lit : plain, 1);
}

void touch_draw(SDL_GPUDevice *device, SDL_GPUCommandBuffer *commands, SDL_GPUTexture *screen, SDL_Window *window)
{
    const SDL_GPUColorTargetInfo target = { .texture = screen, .load_op = SDL_GPU_LOADOP_LOAD, .store_op = SDL_GPU_STOREOP_STORE };
    const float density = SDL_GetWindowDisplayScale(window), alpha = (float)setting(SETTING_TOUCH_OPACITY) / 100;
    const bool flip = setting(SETTING_TOUCH_FLIP);
    SDL_GPURenderPass *pass;
    int width, height;

    if (!controls_by_touch() || density <= 0 || !prepare(device, commands, window) || !SDL_GetWindowSizeInPixels(window, &width, &height))
        return;
    pass = SDL_BeginGPURenderPass(commands, &target, 1, NULL);
    SDL_BindGPUGraphicsPipeline(pass, pipeline);
    SDL_BindGPUFragmentSamplers(pass, 0, &(SDL_GPUTextureSamplerBinding){ texture, sampler }, 1);
    SDL_LockMutex(lock);
    wide = (float)width / density;
    high = (float)height / density;
    if (place >= TOUCH_WALKS)
        draw_stick(commands, pass, doing(ON_LEFT_STICK, 0), !flip, alpha);
    if (place == TOUCH_ON_RAFT)
        draw_stick(commands, pass, doing(ON_RIGHT_STICK, 0), flip, alpha);
    for (int i = 0; i < (int)BUTTONS; i++) {
        const Finger *finger = is_there(i) ? doing(ON_BUTTON, buttons[i].act) : NULL;
        const bool on = stays[i] || (finger && finger->button == i);
        float x, y;
        const float half = where(i, &x, &y);

        if (!is_there(i))
            continue;
        if (on && buttons[i].act == ACT_HAND)
            draw_picture(commands, pass, PICTURE_KNOB, x + finger->x - finger->from_x, y + finger->y - finger->from_y, half * 0.42f, lit_knob, 1);
        draw_picture(commands, pass, (int)buttons[i].icon, x, y, half * (on && !stays[i] ? 0.94f : 1), on ? lit : plain, on ? 1 : alpha);
        if (on && buttons[i].act == ACT_ITEM)
            draw_things(commands, pass, finger);
    }
    SDL_UnlockMutex(lock);
    SDL_EndGPURenderPass(pass);
}
