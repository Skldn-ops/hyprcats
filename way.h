// Public libwayland-client ABI. Only the protocol versions used below are bound.
#include <stddef.h>
#include <stdio.h>
#include <unistd.h>
#include <sys/mman.h>
typedef void *Obj;
typedef struct Interface I;

typedef struct {
    const char *name, *signature;
    const I **types;
} Message;

struct Interface {
    const char *name;
    int version, method_count;
    const Message *methods;
    int event_count;
    const Message *events;
};

extern const I wl_registry_interface, wl_compositor_interface, wl_surface_interface,
    wl_region_interface, wl_shm_interface, wl_shm_pool_interface, wl_buffer_interface,
    wl_subcompositor_interface, wl_subsurface_interface, wl_seat_interface,
    wl_pointer_interface, wl_output_interface;
extern Obj wl_display_connect(const char *);
extern int wl_display_roundtrip(Obj), wl_display_get_fd(Obj), wl_display_dispatch(Obj),
    wl_display_flush(Obj), wl_display_dispatch_pending(Obj);
extern void wl_display_disconnect(Obj), wl_proxy_destroy(Obj);
extern uint32_t wl_proxy_get_version(Obj);
extern Obj wl_proxy_marshal_flags(Obj, uint32_t, const I *, uint32_t, uint32_t, ...);
typedef void (*Fn)(void);
extern int wl_proxy_add_listener(Obj, Fn *, void *);
#define sendreq(o, n, ...)                                                                     \
    wl_proxy_marshal_flags(o, n, NULL, wl_proxy_get_version(o), 0, ##__VA_ARGS__)
#define drop(o, n)                                                                             \
    do {                                                                                       \
        if (o) {                                                                               \
            wl_proxy_marshal_flags(o, n, NULL, wl_proxy_get_version(o), 1);                    \
            o = NULL;                                                                          \
        }                                                                                      \
    } while (0)
#define make(o, n, i, ...)                                                                     \
    wl_proxy_marshal_flags(o, n, &i, wl_proxy_get_version(o), 0, NULL, ##__VA_ARGS__)
#define listen_to(o, arr, data) wl_proxy_add_listener(o, arr, data)
static const I layer = {"zwlr_layer_surface_v1",
                        1,
                        8,
                        (Message[]){{"set_size", "uu", NULL},
                                    {"set_anchor", "u", NULL},
                                    {"set_exclusive_zone", "i", NULL},
                                    {"set_margin", "iiii", NULL},
                                    {"set_keyboard_interactivity", "u", NULL},
                                    {"get_popup", "o", NULL},
                                    {"ack_configure", "u", NULL},
                                    {"destroy", "", NULL}},
                        2,
                        (Message[]){{"configure", "uuu", NULL}, {"closed", "", NULL}}};
static const I shell_i = {"zwlr_layer_shell_v1",
                          1,
                          1,
                          (Message[]){{"get_layer_surface", "no?ous",
                                       (const I *[]){&layer, &wl_surface_interface,
                                                     &wl_output_interface, NULL, NULL}}},
                          0,
                          NULL};
static const I viewport = {"wp_viewport",
                           1,
                           3,
                           (Message[]){{"destroy", "", NULL},
                                       {"set_source", "ffff", NULL},
                                       {"set_destination", "ii", NULL}},
                           0,
                           NULL};
static const I view_i = {
    "wp_viewporter",
    1,
    2,
    (Message[]){{"destroy", "", NULL},
                {"get_viewport", "no", (const I *[]){&viewport, &wl_surface_interface}}},
    0,
    NULL};
static Obj display, registry, comp, subcomp, shm, seat, pointer, shell, view, root, role, vp,
    blank;
static bool configured, dirty, closed;
static double now(void);

static void fatal(const char *msg) {
    fprintf(stderr, "hyprcats: %s\n", msg);
    exit(1);
}

typedef struct {
    Obj buf;
    uint32_t *p;
    bool busy;
} Buffer;

typedef struct {
    Obj surf, sub;
    Buffer b[2];
    uint32_t last[MAX_IMAGE_SIDE][MAX_IMAGE_SIDE];
    bool mask[MAX_SIDE][MAX_SIDE];
    int x, y;
} Surface;

static Surface surfaces[PET_COUNT];

static void release(void *d, Obj buf) {
    (void)buf;
    ((Buffer *)d)->busy = false;
}

static Fn releases[] = {(Fn)release};

static void setup_buffers(void) {
    int size = 4;
    for (int i = 0; i < PET_COUNT; i++) {
        const Slot *s = &slots[i];
        size += 2 * s->character->width * s->character->height * s->scale * s->scale * 4;
    }
    int fd = memfd_create("hyprcats", MFD_CLOEXEC);
    // Один прозрачный пиксель фона и два буфера на каждого кота.
    int off = 4;
    if (fd < 0 || ftruncate(fd, size)) {
        fatal("memfd");
    }
    char *p = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (p == MAP_FAILED) {
        fatal("mmap");
    }
    Obj pool = make(shm, 0, wl_shm_pool_interface, fd, size);
    blank = make(pool, 0, wl_buffer_interface, 0, 1, 1, 4, 0);
    for (int i = 0; i < PET_COUNT; i++) {
        const Slot *slot = &slots[i];
        int w = slot->character->width * slot->scale;
        int h = slot->character->height * slot->scale;
        for (int k = 0; k < 2; k++) {
            Buffer *b = &surfaces[i].b[k];
            b->p = (uint32_t *)(p + off);
            b->buf = make(pool, 0, wl_buffer_interface, off, w, h, w * 4, 0);
            off += w * h * 4;
            listen_to(b->buf, releases, b);
        }
    }
    drop(pool, 1);
    close(fd);
}

static void configure(void *d, Obj o, uint32_t serial, uint32_t w, uint32_t h) {
    (void)d;
    sendreq(o, 6, serial);
    if (w && h) {
        width = w;
        height = h;
    }
    sendreq(vp, 2, width, height);
    if (!configured) {
        arrive(now());
        sendreq(root, 1, blank, 0, 0);
        sendreq(root, 2, 0, 0, 1, 1);
    }
    configured = dirty = true;
}

static void close_role(void *d, Obj o) {
    (void)d;
    (void)o;
    closed = true;
}

static Fn configs[] = {(Fn)configure, (Fn)close_role};

typedef struct {
    Obj obj;
    uint32_t id;
    char name[128];
} Output;

static Output outputs[32];
static Obj current;

static void show(Obj output) {
    if (root) {
        return;
    }
    root = make(comp, 0, wl_surface_interface);
    current = output;
    role = make(shell, 0, layer, root, output, 1u, "hyprcats");
    listen_to(role, configs, NULL);
    sendreq(role, 0, 0u, 0u);
    sendreq(role, 1, 15u);
    sendreq(role, 2, 0);
    sendreq(role, 4, 0u);
    vp = make(view, 1, viewport, root);
    Obj empty = make(comp, 1, wl_region_interface);
    sendreq(root, 5, empty);
    for (int i = 0; i < PET_COUNT; i++) {
        Surface *s = surfaces + i;
        s->surf = make(comp, 0, wl_surface_interface);
        s->sub = make(subcomp, 1, wl_subsurface_interface, s->surf, root);
        s->x = s->y = -9999;
        memset(s->last, 0, sizeof s->last);
        memset(s->mask, 0, sizeof s->mask);
        sendreq(s->surf, 5, empty);
    }
    drop(empty, 0);
    sendreq(root, 6);
}

static void hide(void) {
    for (int i = 0; i < PET_COUNT; i++) {
        drop(surfaces[i].sub, 0);
        drop(surfaces[i].surf, 0);
    }
    drop(vp, 0);
    drop(role, 7);
    drop(root, 0);
    current = NULL;
    configured = leaving = closed = false;
    held_index = -1;
}

static void render(double t) {
    bool changed = dirty;
    dirty = false;
    for (int i = 0; i < PET_COUNT; i++) {
        Surface *s = surfaces + i;
        Pet *c = pets + i;
        sprite(c, t);
        if (memcmp(s->last, c->pixels, sizeof s->last)) {
            Buffer *b = &s->b[s->b[0].busy ? 1 : 0];
            if (b->busy) {
                dirty = true;
                continue;
            }
            memcpy(s->last, c->pixels, sizeof s->last);
            for (int y = 0; y < c->art->height; y++) {
                for (int x = 0; x < c->art->width; x++) {
                    s->mask[y][x] = visible_cell(c, x, y);
                }
            }
            scale_sprite(c, b->p);
            sendreq(s->surf, 1, b->buf, 0, 0);
            sendreq(s->surf, 2, 0, 0, c->w, c->h);
            sendreq(s->surf, 6);
            b->busy = changed = true;
        }
        int x = round(c->x), y = round(c->y);
        if (x != s->x || y != s->y) {
            sendreq(s->sub, 1, x, y);
            s->x = x;
            s->y = y;
            changed = true;
        }
    }
    // Обновляем область ввода и при истечении интервала двойного клика.
    static int old_x = -1, old_y = -1;
    int x = -1, y = -1;
    bool target = hop_target(t, &x, &y);
    changed |= old_x != x || old_y != y;
    old_x = x;
    old_y = y;
    if (!changed) {
        return;
    }

    // Объединяем соседние непрозрачные клетки в полосы для области ввода.
    Obj region = make(comp, 1, wl_region_interface);
    for (int i = 0; i < PET_COUNT && !leaving; i++) {
        Surface *s = surfaces + i;
        const Pet *c = &pets[i];
        for (int j = 0; j < c->art->height; j++) {
            for (int x = 0; x < c->art->width;) {
                if (!s->mask[j][x]) {
                    x++;
                    continue;
                }
                int start = x;
                while (x < c->art->width && s->mask[j][x]) {
                    x++;
                }
                sendreq(region, 1, s->x + start * c->scale, s->y + j * c->scale,
                        (x - start) * c->scale, c->scale);
            }
        }
    }
    if (target) {
        int side = 2 * CLICK_RADIUS + 1;
        sendreq(region, 1, x - CLICK_RADIUS, y - CLICK_RADIUS, side, side);
    }
    sendreq(root, 5, region);
    drop(region, 0);
    sendreq(root, 6);
}

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"

static void enter(void *d, Obj o, uint32_t serial, Obj surf, int x, int y) {
    mouse_x = x / 256.0;
    mouse_y = y / 256.0;
}

static void leave(void *d, Obj o, uint32_t serial, Obj surf) {
    if (held_index >= 0) {
        button(MOUSE_LEFT, false, now());
    }
}

static void move_event(void *d, Obj o, uint32_t ms, int x, int y) {
    motion(x / 256.0, y / 256.0, now());
}

static void click(void *d, Obj o, uint32_t serial, uint32_t ms, uint32_t key, uint32_t state) {
    button(key, state, now());
}

static void wheel(void *d, Obj o, uint32_t ms, uint32_t axis, int value) {
    if (value && axis == 0) {
        button(WHEEL_EVENT, true, now());
    }
}

static Fn pointers[] = {(Fn)enter, (Fn)leave, (Fn)move_event, (Fn)click, (Fn)wheel};

static void caps(void *d, Obj o, uint32_t flags) {
    if ((flags & 1) && !pointer) {
        pointer = make(o, 0, wl_pointer_interface);
        listen_to(pointer, pointers, NULL);
    }
}

static Fn seats[] = {(Fn)caps};

static void geometry(void *d, Obj o, int x, int y, int w, int h, int sub, const char *m,
                     const char *n, int tr) {}

static void mode(void *d, Obj o, uint32_t flags, int w, int h, int rate) {}

static void done(void *d, Obj o) {}

static void scale(void *d, Obj o, int n) {}

static void output_name(void *d, Obj o, const char *s) {
    snprintf(((Output *)d)->name, 128, "%s", s);
}

static void description(void *d, Obj o, const char *s) {}

static Fn out_events[] = {(Fn)geometry, (Fn)mode,        (Fn)done,
                          (Fn)scale,    (Fn)output_name, (Fn)description};

static void global(void *d, Obj r, uint32_t id, const char *name, uint32_t version) {
    if (!strcmp(name, "wl_output") && version >= 4) {
        for (int i = 0; i < 32; i++) {
            if (!outputs[i].obj) {
                Output *out = outputs + i;
                out->id = id;
                out->obj = wl_proxy_marshal_flags(r, 0, &wl_output_interface, 4, 0, id, name,
                                                  4u, NULL);
                listen_to(out->obj, out_events, out);
                break;
            }
        }
    }
#define BIND(target, iface)                                                                    \
    if (!target && !strcmp(name, iface.name))                                                  \
    target = wl_proxy_marshal_flags(r, 0, &iface, 1, 0, id, name, 1u, NULL)
    BIND(comp, wl_compositor_interface);
    BIND(subcomp, wl_subcompositor_interface);
    BIND(shm, wl_shm_interface);
    BIND(shell, shell_i);
    BIND(view, view_i);
    if (!seat && !strcmp(name, "wl_seat")) {
        BIND(seat, wl_seat_interface);
        listen_to(seat, seats, NULL);
    }
}

static void removed(void *d, Obj r, uint32_t id) {
    for (int i = 0; i < 32; i++) {
        if (outputs[i].id == id) {
            if (current == outputs[i].obj) {
                closed = true;
            }
            drop(outputs[i].obj, 0);
            outputs[i] = (Output){0};
        }
    }
}

#pragma GCC diagnostic pop
static Fn globals[] = {(Fn)global, (Fn)removed};

static void init_display(void) {
    display = wl_display_connect(NULL);
    if (!display) {
        fatal("Нет соединения с Wayland");
    }
    registry = wl_proxy_marshal_flags(display, 1, &wl_registry_interface, 1, 0, NULL);
    listen_to(registry, globals, NULL);
    if (wl_display_roundtrip(display) < 0 || !comp || !subcomp || !view || !shm || !shell ||
        !seat) {
        fatal("Нужны Wayland, layer-shell, viewporter, subcompositor и seat");
    }
    if (wl_display_roundtrip(display) < 0) {
        fatal("Wayland disconnected");
    }
    setup_buffers();
}
