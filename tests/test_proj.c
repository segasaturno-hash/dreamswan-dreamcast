/* ws_project: las esquinas y la escala de cada orientacion, y que el giro es un giro (conserva distancias y orientacion). */
#include "../dc/proj.h"
#include <math.h>
#include <stdio.h>

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FALLO: " __VA_ARGS__); printf("\n"); fails++; } } while (0)
static int near(float a, float b) { return fabsf(a - b) < 0.01f; }

static void P(int rot, float x, float y, float *sx, float *sy) { ws_project(rot, x, y, sx, sy); }

int main(void) {
    float ax, ay, bx, by, cx, cy;

    /* horizontal: 640 de ancho, 411 de alto centrado */
    P(GPU_ROT_NONE, 0, 0, &ax, &ay); P(GPU_ROT_NONE, 224, 144, &bx, &by);
    CHECK(near(ax, 0) && near(bx, 640), "horizontal ocupa 640 de ancho (%f..%f)", ax, bx);
    CHECK(near(by - ay, 144 * 640.0f / 224) && near(ay + by, 480), "horizontal centrado en vertical (%f..%f)", ay, by);

    /* giro horario: la esquina superior izquierda va a la superior derecha del rectangulo vertical; la superior derecha, a la inferior derecha */
    P(GPU_ROT_CW, 0, 0, &ax, &ay); P(GPU_ROT_CW, 224, 0, &bx, &by); P(GPU_ROT_CW, 0, 144, &cx, &cy);
    float w = 144 * 480.0f / 224, x0 = (640 - w) / 2;
    CHECK(near(ax, x0 + w) && near(ay, 0), "CW: (0,0) -> arriba a la derecha (%f,%f)", ax, ay);
    CHECK(near(bx, x0 + w) && near(by, 480), "CW: (224,0) -> abajo a la derecha (%f,%f)", bx, by);
    CHECK(near(cx, x0) && near(cy, 0), "CW: (0,144) -> arriba a la izquierda (%f,%f)", cx, cy);

    /* giro antihorario: (0,0) -> abajo a la izquierda; (224,0) -> arriba a la izquierda */
    P(GPU_ROT_CCW, 0, 0, &ax, &ay); P(GPU_ROT_CCW, 224, 0, &bx, &by); P(GPU_ROT_CCW, 0, 144, &cx, &cy);
    CHECK(near(ax, x0) && near(ay, 480), "CCW: (0,0) -> abajo a la izquierda (%f,%f)", ax, ay);
    CHECK(near(bx, x0) && near(by, 0), "CCW: (224,0) -> arriba a la izquierda (%f,%f)", bx, by);
    CHECK(near(cx, x0 + w) && near(cy, 480), "CCW: (0,144) -> abajo a la derecha (%f,%f)", cx, cy);

    /* un giro conserva distancias (escala uniforme) y el sentido: el determinante del mapa tiene el mismo signo que en horizontal */
    for (int rot = 0; rot < 3; rot++) {
        float o[2], px[2], py[2], s0;
        P(rot, 10, 10, &o[0], &o[1]); P(rot, 110, 10, &px[0], &px[1]); P(rot, 10, 90, &py[0], &py[1]);
        float dxx = px[0] - o[0], dxy = px[1] - o[1], dyx = py[0] - o[0], dyy = py[1] - o[1];
        float lx = sqrtf(dxx * dxx + dxy * dxy), ly = sqrtf(dyx * dyx + dyy * dyy);
        s0 = rot == 0 ? 640.0f / 224 : 480.0f / 224;
        CHECK(near(lx, 100 * s0) && near(ly, 80 * s0), "modo %d: escala uniforme (%f, %f)", rot, lx, ly);
        float det = dxx * dyy - dxy * dyx;
        CHECK(det > 0, "modo %d: conserva la orientacion (det %f)", rot, det);
        CHECK(fabsf(dxx * dyx + dxy * dyy) < 0.01f, "modo %d: ejes perpendiculares", rot);
    }

    /* el rectangulo girado cabe en 640x480 */
    for (int rot = 1; rot < 3; rot++)
        for (int c = 0; c < 4; c++) {
            float sx, sy; P(rot, (c & 1) ? 224 : 0, (c & 2) ? 144 : 0, &sx, &sy);
            CHECK(sx >= -0.01f && sx <= 640.01f && sy >= -0.01f && sy <= 480.01f, "modo %d esquina %d dentro de la pantalla", rot, c);
        }

    printf(fails ? "%d FALLOS\n" : "OK: proyeccion y rotacion\n", fails);
    return fails != 0;
}
