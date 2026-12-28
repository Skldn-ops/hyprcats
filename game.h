#pragma once
#include "character.h"

// Колесо передаём как внутреннее событие, отдельно от кодов кнопок Linux.
enum { MOUSE_LEFT = 272, MOUSE_RIGHT = 273, WHEEL_EVENT = 1000 };

enum { CLICK_RADIUS = 10 };

enum state { REST, WALK, HELD, AIR, PLAY, SLEEP, EXITING, ENTER };

typedef struct {
    double x, y;   // Левый верхний угол поверхности.
    double vx, vy; // Скорость в пикселях в секунду.
    double until;  // В ENTER это целевая координата X, в REST, WALK и PLAY — время окончания.
    double sleep_at, heart_until, flip_until, landing_until, flight_started;
    double click_heart_until, hop_at; // Конец показа сердечка и начало прыжка.
    double pet_distance;
    int face; // +1 вправо, -1 влево.
    const Character *art;
    int scale, w, h; // Размер поверхности с учётом масштаба.
    bool flying, low_drop;
    uint32_t *sheet;
    const Clip *playing;
    double clip_start;
    int last_frame, last_face, last_heart;
    enum state mode;
    uint32_t pixels[MAX_IMAGE_SIDE][MAX_IMAGE_SIDE];
} Pet;

extern Pet pets[PET_COUNT];
extern int width, height, held_index;
extern double mouse_x, mouse_y;
extern bool leaving;

double bound(double x, double lo, double hi);
double floor_y(const Pet *c);
double air_floor(const Pet *c);
double flare_height(const Pet *c);
void arrive(double t);
void escape(void);
int hit(double x, double y);
void motion(double x, double y, double t);
void button(int key, bool down, double t);
bool advance(double t, double dt);
bool hop_target(double t, int *x, int *y);
