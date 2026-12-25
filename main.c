#define _GNU_SOURCE
#include <time.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <poll.h>
#include <errno.h>
#include <signal.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include "animation.h"
#include "way.h"

typedef void *Json;
extern const char *json_object_get_string(Json);
extern Json json_tokener_parse(const char *), json_object_object_get(Json, const char *),
    json_object_array_get_idx(Json, size_t);
extern int json_object_get_int(Json), json_object_put(Json), json_object_is_type(Json, int);
extern size_t json_object_array_length(Json);
#define field json_object_object_get
#define number(o, k) json_object_get_int(field(o, k))
static volatile sig_atomic_t stop;

static void finish(int sig) {
    (void)sig;
    stop = 1;
}

static double now(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec * 1e-9;
}

static int ipc(const char *file) {
    struct sockaddr_un a = {.sun_family = AF_UNIX};
    int n = snprintf(a.sun_path, sizeof a.sun_path, "%s/hypr/%s/%s", getenv("XDG_RUNTIME_DIR"),
                     getenv("HYPRLAND_INSTANCE_SIGNATURE"), file);
    if (n < 0 || (size_t)n >= sizeof a.sun_path) {
        fatal("Слишком длинный путь IPC");
    }
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) {
        return -1;
    }
    struct timeval tv = {.tv_sec = 1};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    if (connect(fd, (struct sockaddr *)&a, sizeof a)) {
        close(fd);
        return -1;
    }
    return fd;
}

static Json query(const char *req) {
    int fd = ipc(".socket.sock");
    if (fd < 0) {
        return NULL;
    }
    char data[65536];
    size_t used = 0;
    if (send(fd, req, strlen(req), MSG_NOSIGNAL) != (ssize_t)strlen(req)) {
        close(fd);
        return NULL;
    }
    while (used < sizeof data - 1) {
        ssize_t n = read(fd, data + used, sizeof data - 1 - used);
        if (n < 0) {
            close(fd);
            return NULL;
        }
        if (!n) {
            break;
        }
        used += n;
    }
    close(fd);
    data[used] = 0;
    Json obj = json_tokener_parse(data);
    if (!json_object_is_type(obj, 5)) {
        if (obj) {
            json_object_put(obj);
        }
        return NULL;
    }
    return obj;
}

static int home = 1, departure, first = 0;

static bool busy(Json ws, int id) {
    for (size_t i = 0; i < json_object_array_length(ws); i++) {
        Json o = json_object_array_get_idx(ws, i);
        if (number(o, "id") == id && number(o, "windows") > 0) {
            return true;
        }
    }
    return false;
}

static int choose(Json ws, int previous) {
    int id = busy(ws, previous) ? previous : 1;
    while (busy(ws, id)) {
        id++;
    }
    return id;
}

static bool refresh(void) {
    Json ws = query("j/workspaces"), ms = query("j/monitors");
    bool valid = ws && ms;
    if (valid) {
        int old = home;
        int free_id = choose(ws, 1);
        if (busy(ws, home) || free_id != first) {
            home = choose(ws, home);
        }
        first = free_id;
        bool found = false, can_exit = false;
        size_t count = json_object_array_length(ms);
        for (size_t j = 0; j < count; j++) {
            Json m = json_object_array_get_idx(ms, j);
            int active = number(field(m, "activeWorkspace"), "id");
            if (number(field(m, "specialWorkspace"), "id")) {
                continue;
            }
            const char *name = json_object_get_string(field(m, "name"));
            Obj output = NULL;
            for (int i = 0; name && i < 32; i++) {
                if (!strcmp(outputs[i].name, name)) {
                    output = outputs[i].obj;
                }
            }
            if (!output && count > 1) {
                continue;
            }
            if (active == home) {
                if (leaving || current != output) {
                    hide();
                }
                show(output);
                found = true;
                break;
            }
            if (configured && output == current && active == (leaving ? departure : old) &&
                busy(ws, active)) {
                can_exit = true;
            }
        }
        if (!found) {
            if (!can_exit) {
                hide();
            } else if (!leaving) {
                departure = old;
                escape();
            }
        }
    } else {
        hide();
    }
    if (ws) {
        json_object_put(ws);
    }
    if (ms) {
        json_object_put(ms);
    }
    return valid;
}

static bool relevant(const char *s) {
    const char *names[] = {"workspace",  "focusedmon",    "openwindow",      "closewindow",
                           "movewindow", "monitor",       "activespecial",   "configreloaded",
                           "pin",        "moveworkspace", "createworkspace", "destroyworkspace",
                           NULL};
    for (int i = 0; names[i]; i++) {
        if (!strncmp(s, names[i], strlen(names[i]))) {
            return true;
        }
    }
    return false;
}

static int events(int fd) {
    static char name[48];
    static size_t pos;
    char data[8192];
    ssize_t n = read(fd, data, sizeof data);
    if (n <= 0) {
        pos = 0;
        return -1;
    }
    int changed = 0;
    for (ssize_t i = 0; i < n; i++) {
        if (data[i] == '\n') {
            name[pos] = 0;
            changed |= relevant(name);
            pos = 0;
        } else if (pos < sizeof name - 1) {
            name[pos++] = data[i];
        }
    }
    return changed;
}

int main(void) {
    if (!getenv("HYPRLAND_INSTANCE_SIGNATURE") || !getenv("XDG_RUNTIME_DIR")) {
        fatal("Запустите из Hyprland");
    }
    signal(SIGTERM, finish);
    signal(SIGINT, finish);
    signal(SIGPIPE, SIG_IGN);
    srand(time(NULL));
    const char *home_dir = getenv("HOME");
    const char *xdg = getenv("XDG_CONFIG_HOME");
    char config[PATH_MAX], root[PATH_MAX];
    if (!home_dir ||
        snprintf(root, sizeof root, "%s/.local/share/hyprcats/characters", home_dir) >=
            (int)sizeof root ||
        snprintf(config, sizeof config, "%s%s/hyprcats/config.ini",
                 xdg && *xdg ? xdg : home_dir,
                 xdg && *xdg ? "" : "/.config") >= (int)sizeof config) {
        fatal("Проверьте HOME и XDG_CONFIG_HOME");
    }
    bool missing = access(config, F_OK) < 0 && errno == ENOENT;
    if (!load_characters(missing ? NULL : config, root)) {
        fatal("Ошибка загрузки персонажей");
    }
    atexit(unload_characters);
    init_display();
    int fd = ipc(".socket2.sock");
    if (fd < 0) {
        fatal("Нет соединения с IPC Hyprland");
    }
    if (!refresh()) {
        fatal("Ошибка чтения рабочих столов Hyprland");
    }
    if (write(4, "1", 1) != 1) {
        fatal("Запускайте через hyprcats on");
    }
    close(4);

    // Время следующего кадра, предыдущего обновления и сверки с Hyprland.
    double next_frame = 0, last_frame = now(), next_sync = now() + 60;
    while (!stop) {
        double t = now();
        if (t >= next_sync) {
            bool ok = refresh();
            next_sync = now() + (ok ? 60 : 2);
            next_frame = 0;
        }
        t = now();
        if (closed) {
            hide();
            next_sync = t + 1;
        }
        if (configured && t >= next_frame) {
            bool fast = advance(t, bound(t - last_frame, 0, 0.05));
            last_frame = t;
            if (leaving && pets[0].x >= width && pets[1].x >= width) {
                hide();
            } else {
                render(t);
            }
            next_frame = t + frame_delay(t, fast);
        }
        if (wl_display_dispatch_pending(display) < 0) {
            break;
        }
        int writable = 0;
        if (wl_display_flush(display) < 0) {
            if (errno != EAGAIN) {
                break;
            }
            writable = POLLOUT;
        }

        // Wayland, события Hyprland и канал команды off.
        struct pollfd p[] = {{wl_display_get_fd(display), POLLIN | writable, 0},
                             {fd, POLLIN, 0},
                             {3, POLLIN, 0}};
        int timeout = ceil(
            1000 * fmax(0, (configured ? fmin(next_sync, next_frame) : next_sync) - now()));
        int rc = poll(p, 3, timeout);
        if (rc < 0) {
            if (errno == EINTR) {
                continue;
            }
            break;
        }
        if (p[2].revents) {
            stop = 1;
            break;
        }
        if (p[0].revents & (POLLHUP | POLLERR) || p[1].revents & (POLLHUP | POLLERR)) {
            break;
        }
        if (p[0].revents & POLLIN) {
            if (wl_display_dispatch(display) < 0) {
                break;
            }
            if (held_index >= 0 || dirty) {
                next_frame = fmin(next_frame, last_frame + 0.016);
            } else {
                next_frame = fmin(next_frame, last_frame + 1.0 / 30);
            }
        }
        if (p[1].revents & POLLIN) {
            int r = events(fd);
            if (r < 0) {
                break;
            }
            if (r) {
                next_sync = fmin(next_sync, now() + 0.025);
            }
        }
    }
    close(fd);
    wl_display_disconnect(display);
    return stop ? 0 : 1;
}
