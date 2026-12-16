// Touch control for Iggle Pop: the original maze uses the mouse for steering
// and a *distinct* left click or Space for boost. A menu drag must still hold
// the left button for sliders; maze drags must never spend a boost.
extern bool iggle_inside_picture(float x, float y);
#ifdef IGGLE_STRETCH_VIEW
extern void iggle_window_delta_to_game(float x, float y, float *out_x, float *out_y);
static _Atomic uint32_t story_owner;

// Called only at this build's original Story Screen state transitions.
void iggle_story_prompt(uint32_t owner, uint32_t visible) {
    if (visible) atomic_store(&story_owner, owner);
    else atomic_compare_exchange_strong(&story_owner, &owner, 0u);
}

static bool story_skip_hit(float x, float y) {
    int32_t gx, gy;
    if (atomic_load(&g_text_box_shown) || !iggle_inside_picture(x,y)) return false;
    zvk_window_to_logical(x,y,&gx,&gy);
    // 640x480 storyScreen.xml places "[Esc] to skip." right-aligned at 608,450.
    return gx >= 520 && gy >= 420;
}
#endif
static _Atomic int64_t maze_tick;
// The Windows cursor is relative to the hero, not the finger. Use the
// original direction key path so a rightward drag anywhere means right.
// Menu interactions continue to send real cursor and click coordinates.
static struct {
    int32_t pointer, boost;
    bool held, steering, moved, boosted;
    float x, y, origin_x, origin_y;
    int64_t start;
    uint32_t hardware, touch_keys;
#ifdef IGGLE_STRETCH_VIEW
    uint32_t skip_owner;
#endif
} input = { .pointer = -1, .boost = -1 };

bool iggle_maze_cursor(uint32_t caller) {
    if (caller != 0x439804u && caller != 0x4398a9u && caller != 0x439e43u)
        return false;
    atomic_store(&maze_tick, monotonic_ns());
#ifdef IGGLE_STRETCH_VIEW
    atomic_store(&story_owner, 0u);
#endif
    return false; // let the keyboard handler recenter its virtual cursor
}

static void virtual_keys(uint32_t mask) {
    uint32_t before = input.touch_keys | input.hardware;
    uint32_t after = mask | input.hardware;
    input.touch_keys = mask;
    // Always release an older axis before pressing a new one.
    for (uint32_t i = 0; i < 5; i++)
        if ((before & ~after) & (1u << i))
            win32_post_input(WM_KEYUP, i == 4 ? 0x20u : 0x25u + i, 0xc0000001u);
    for (uint32_t i = 0; i < 5; i++) {
        if (!((after & ~before) & (1u << i))) continue;
        win32_post_input(WM_KEYDOWN, i == 4 ? 0x20u : 0x25u + i, 1);
        if (i == 4) win32_post_input(WM_CHAR, 0x20u, 1);
    }
}

static void steer(float dx,float dy,float raw_dx,float raw_dy,float dead) {
    float ax=fabsf(dx), ay=fabsf(dy);
    uint32_t previous=input.touch_keys & 15u, direction=0;
    if (ax>dead || ay>dead) {
        // Favor the previous axis near a diagonal. Limit thumb travel so
        // reversing does not require returning to the original down point.
        bool horizontal = previous & 5u ? ax * 1.18f >= ay :
                          previous & 10u ? ax > ay * 1.18f : ax >= ay;
        direction=horizontal ? (dx<0 ? 1u : 4u) : (dy<0 ? 2u : 8u);
        float major = ax>ay ? ax:ay, travel=dead*4.0f;
        if (major>travel) {
            float scale=travel/major;
            input.origin_x=input.x-raw_dx*scale;
            input.origin_y=input.y-raw_dy*scale;
        }
    }
    virtual_keys((input.touch_keys & 16u) | direction);
}

static void release_touch(void) {
    if (input.held) mouse(WM_LBUTTONUP, input.x, input.y, 0);
    virtual_keys(0);
    input.held = false;
    input.steering = false;
    input.pointer = -1;
    input.boost = -1;
#ifdef IGGLE_STRETCH_VIEW
    input.skip_owner = 0;
#endif
}

static void release_input(void) {
    release_touch();
    for (uint32_t i = 0; i < 5; ++i)
        if (input.hardware & (1u << i))
            win32_post_input(WM_KEYUP, i == 4 ? 0x20u : 0x25u + i, 0xc0000001u);
    input.hardware = 0;
    atomic_store(&maze_tick, 0);
}

static bool handle_direction(int32_t code, int32_t action) {
    uint32_t slot;
    switch (code) {
        case AKEYCODE_DPAD_LEFT:  slot = 0; break;
        case AKEYCODE_DPAD_UP:    slot = 1; break;
        case AKEYCODE_DPAD_RIGHT: slot = 2; break;
        case AKEYCODE_DPAD_DOWN:  slot = 3; break;
        case AKEYCODE_SPACE:
            if (atomic_load(&g_text_box_shown) && !(input.hardware & 16u)) return false;
            slot = 4; break;
        default: return false;
    }
    const uint32_t bit = 1u << slot, vk = slot == 4 ? 0x20u : slot + 0x25u;
    if (action == AKEY_EVENT_ACTION_DOWN && !(input.hardware & bit)) {
        input.hardware |= bit;
        if (!(input.touch_keys & bit)) {
            win32_post_input(WM_KEYDOWN, vk, 1u);
            if (slot == 4) win32_post_input(WM_CHAR, vk, 1u);
        }
    } else if (action == AKEY_EVENT_ACTION_UP && (input.hardware & bit)) {
        input.hardware &= ~bit;
        if (!(input.touch_keys & bit)) win32_post_input(WM_KEYUP, vk, 0xc0000001u);
    }
    return true;
}

static int32_t on_input(struct android_app *app, AInputEvent *event) {
#ifdef IGGLE_STRETCH_VIEW
    (void)app;
#endif
    if (AInputEvent_getType(event) == AINPUT_EVENT_TYPE_KEY) {
        int32_t code = AKeyEvent_getKeyCode(event);
        int32_t action = AKeyEvent_getAction(event);
        if (code == AKEYCODE_BACK || code == AKEYCODE_ESCAPE) {
            if (action == AKEY_EVENT_ACTION_UP) key(0x1Bu);
            return 1;
        }
        if (handle_direction(code, action)) return 1;
        if (action != AKEY_EVENT_ACTION_DOWN) return 0;
        if (code == AKEYCODE_ENTER || code == AKEYCODE_NUMPAD_ENTER) request_keyboard(false);
        return type_key(code, AKeyEvent_getMetaState(event));
    }
    if (AInputEvent_getType(event) != AINPUT_EVENT_TYPE_MOTION) return 0;
    int raw = AMotionEvent_getAction(event);
    const int action = raw & AMOTION_EVENT_ACTION_MASK;
    const size_t index = (size_t)((raw & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK)
                                     >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT);
    const size_t count = AMotionEvent_getPointerCount(event);
    if (action == AMOTION_EVENT_ACTION_CANCEL || count == 0 || index >= count) {
        release_touch();
        return 1;
    }
    const int id = AMotionEvent_getPointerId(event, index);
    const float x = AMotionEvent_getX(event, index), y = AMotionEvent_getY(event, index);
    const int64_t now = monotonic_ns();
    if (action == AMOTION_EVENT_ACTION_HOVER_MOVE) {
        if (iggle_inside_picture(x,y)) mouse(WM_MOUSEMOVE, x, y, 0);
        return 1;
    }
    if (action == AMOTION_EVENT_ACTION_DOWN) {
        release_touch();
        if (!iggle_inside_picture(x,y)) return 1;
        input.pointer = id;
        input.origin_x = input.x = x;
        input.origin_y = input.y = y;
        input.start = now;
        input.moved = input.boosted = false;
#ifdef IGGLE_STRETCH_VIEW
        uint32_t owner=atomic_load(&story_owner);
        if (owner && story_skip_hit(x,y)) {
            input.skip_owner=owner;
            return 1;
        }
#endif
        const int64_t tick = atomic_load(&maze_tick);
        input.steering = tick > 0 && now - tick < 250000000LL
                      && !atomic_load(&g_text_box_shown);
        if (!input.steering) {
            mouse(WM_MOUSEMOVE, x, y, 0);
            mouse(WM_LBUTTONDOWN, x, y, 1);
            input.held = true;
        }
    } else if (action == AMOTION_EVENT_ACTION_POINTER_DOWN) {
#ifdef IGGLE_STRETCH_VIEW
        if (input.skip_owner) {
            release_touch(); // a multi-finger gesture is not a skip
            return 1;
        }
#endif
        if (input.pointer < 0 || input.boost >= 0) return 1;
        if (input.steering) {
            input.boosted = true;
            input.boost = id;
            virtual_keys(input.touch_keys | 16u);
        } else if (atomic_load(&g_text_box_shown)) {
            request_keyboard(true);
        }
    } else if (action == AMOTION_EVENT_ACTION_MOVE) {
#ifdef IGGLE_STRETCH_VIEW
        if (input.skip_owner) return 1;
#endif
        for (size_t i = 0; i < count; ++i) {
            if (AMotionEvent_getPointerId(event, i) != input.pointer) continue;
            input.x = AMotionEvent_getX(event,i);
            input.y = AMotionEvent_getY(event,i);
            const float raw_dx=input.x-input.origin_x, raw_dy=input.y-input.origin_y;
            float dx=raw_dx, dy=raw_dy;
#ifdef IGGLE_STRETCH_VIEW
            const float threshold=480.f*0.018f;
            iggle_window_delta_to_game(raw_dx,raw_dy,&dx,&dy);
#else
            float threshold = app->window ? ANativeWindow_getHeight(app->window) * 0.018f : 16.f;
            if (threshold < 8.f) threshold = 8.f;
#endif
            if (fabsf(dx)>threshold || fabsf(dy)>threshold) input.moved = true;
            if (input.steering)
                steer(dx,dy,raw_dx,raw_dy,threshold);
            else
                mouse(WM_MOUSEMOVE, input.x, input.y, input.held ? 1u : 0u);
            break;
        }
    } else if (action == AMOTION_EVENT_ACTION_UP || action == AMOTION_EVENT_ACTION_POINTER_UP) {
        if (id == input.boost) {
            virtual_keys(input.touch_keys & ~16u);
            input.boost = -1;
        } else if (id == input.pointer) {
#ifdef IGGLE_STRETCH_VIEW
            if (input.skip_owner) {
                uint32_t owner=input.skip_owner;
                if (story_skip_hit(x,y) &&
                    atomic_compare_exchange_strong(&story_owner,&owner,0u)) key(0x1Bu);
                release_touch();
                return 1;
            }
#endif
            input.x = x;
            input.y = y;
            if (input.steering && !input.moved && !input.boosted && now-input.start < 225000000LL) {
                virtual_keys(input.touch_keys | 16u);
            }
            if (atomic_load(&g_text_box_shown)) {
                int32_t gx, gy;
                zvk_window_to_logical(x, y, &gx, &gy);
                // Final runtime layout differs from the XML group's anchor.
                // 1280x720 observation: x=486..776, y=198..264, scaled 1.5x
                // after a 160px side bar. Done begins at logical y=185.
                if (gx >= 207 && gx < 425 && gy >= 119 && gy < 182) request_keyboard(true);
            }
            release_touch();
        }
    }
    return 1;
}
