#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "esp_timer.h"
#include "esp_random.h"

const uint8_t FILAS[8] = {3, 1, 22, 23, 26, 25, 33, 0}; 
const uint8_t COL_ROJO[8] = {21, 19, 18, 5, 15, 32, 9, 2};
const uint8_t COL_VERDE[8] = {10, 17, 16, 4, 27, 14, 12, 13};

#define BTN_IZQ 34
#define BTN_DER 35
#define BTN_GIR 39

const int8_t PIEZAS_BASE[7][4][2] = {
    {{0,0}, {1,0}, {0,1}, {1,1}}, // 0: Cuadrado (O)
    {{0,1}, {1,1}, {2,1}, {3,1}}, // 1: Barra (I)
    {{0,0}, {1,0}, {1,1}, {2,1}}, // 2: S
    {{1,0}, {2,0}, {0,1}, {1,1}}, // 3: Z
    {{0,0}, {0,1}, {1,1}, {2,1}}, // 4: L
    {{2,0}, {0,1}, {1,1}, {2,1}}, // 5: J
    {{1,0}, {0,1}, {1,1}, {2,1}}  // 6: T
};

uint8_t tablero[8][8] = {0}; 
int pieza_x, pieza_y, pieza_tipo, pieza_rot;
int lineas_completadas = 0;
bool color_verde = false;
bool game_over = false;

void obtener_pos_rotada(int tipo, int bloque, int rot, int *rx, int *ry) {
    int x = PIEZAS_BASE[tipo][bloque][0];
    int y = PIEZAS_BASE[tipo][bloque][1];
    
    for(int i = 0; i < rot; i++) {
        int temp = x;
        x = 2 - y; 
        y = temp;
    }
    *rx = x;
    *ry = y;
}

void init_hw() {
    gpio_config_t io_conf = {
        .intr_type = GPIO_INTR_DISABLE,
        .mode = GPIO_MODE_OUTPUT,
        .pin_bit_mask = 0
    };
    for(int i=0; i<8; i++) {
        io_conf.pin_bit_mask |= (1ULL << FILAS[i]) | (1ULL << COL_ROJO[i]) | (1ULL << COL_VERDE[i]);
    }
    gpio_config(&io_conf);

    gpio_config_t btn_conf = {
        .intr_type = GPIO_INTR_DISABLE,
        .mode = GPIO_MODE_INPUT,
        .pin_bit_mask = (1ULL << BTN_IZQ) | (1ULL << BTN_DER) | (1ULL << BTN_GIR),
        .pull_up_en = 0, 
        .pull_down_en = 0
    };
    gpio_config(&btn_conf);
}

void refrescar_pantalla() {
    for (int f = 0; f < 8; f++) {
        gpio_set_level(FILAS[f], 1); 
        for (int c = 0; c < 8; c++) {
            bool encender = tablero[f][c];
            
            for(int p=0; p<4; p++) {
                int rx, ry;
                obtener_pos_rotada(pieza_tipo, p, pieza_rot, &rx, &ry);
                if(f == pieza_y + ry && c == pieza_x + rx) encender = true;
            }

            if (encender) {
                if (color_verde) gpio_set_level(COL_VERDE[c], 0);
                else gpio_set_level(COL_ROJO[c], 0);
            }
        }
        vTaskDelay(pdMS_TO_TICKS(1));
        gpio_set_level(FILAS[f], 0);
        for(int i=0; i<8; i++) { gpio_set_level(COL_ROJO[i], 1); gpio_set_level(COL_VERDE[i], 1); }
    }
}

void nueva_pieza() {
    pieza_x = 2; pieza_y = 0;
    pieza_tipo = esp_random() % 7;
    pieza_rot = 0;
}

void revisar_lineas() {
    for (int f = 7; f >= 0; f--) {
        bool llena = true;
        for (int c = 0; c < 8; c++) if (!tablero[f][c]) llena = false;
        if (llena) {
            lineas_completadas++;
            if (lineas_completadas % 2 == 0) {
                color_verde = !color_verde;
            }

            for (int r = f; r > 0; r--) memcpy(tablero[r], tablero[r-1], 8);
            memset(tablero[0], 0, 8);
            f++; 
        }
    }
}

void logica_juego_task(void *pvParameters) {
    uint32_t last_fall = 0;
    while (1) {
        // BOTÓN IZQUIERDA
        if (gpio_get_level(BTN_IZQ) == 0) {
            bool choca_izq = false;
            for(int p=0; p<4; p++) {
                int rx, ry;
                obtener_pos_rotada(pieza_tipo, p, pieza_rot, &rx, &ry);
                if ((pieza_x + rx - 1) < 0 || (pieza_y + ry >= 0 && tablero[pieza_y + ry][pieza_x + rx - 1])) {
                    choca_izq = true;
                }
            }
            if (!choca_izq) 
            pieza_x--;
            vTaskDelay(pdMS_TO_TICKS(150));
        }
        // BOTÓN DERECHA
        if (gpio_get_level(BTN_DER) == 0) {
            bool choca_der = false;
            for(int p=0; p<4; p++) {
                int rx, ry;
                obtener_pos_rotada(pieza_tipo, p, pieza_rot, &rx, &ry);
                if ((pieza_x + rx + 1) > 7 || (pieza_y + ry >= 0 && tablero[pieza_y + ry][pieza_x + rx + 1])) {
                    choca_der = true;
                }
            }
            if (!choca_der) 
            pieza_x++;
            vTaskDelay(pdMS_TO_TICKS(150));
}
        // BOTÓN GIRAR
        if (gpio_get_level(BTN_GIR) == 0) {
            pieza_rot = (pieza_rot + 1) % 4;
            vTaskDelay(pdMS_TO_TICKS(250)); // Debounce
        }

        // CAÍDA
        uint32_t now = esp_timer_get_time() / 1000;
        if (now - last_fall > 700) {
            bool colision = false;
            for(int p=0; p<4; p++) {
                int rx, ry;
                obtener_pos_rotada(pieza_tipo, p, pieza_rot, &rx, &ry);
                int nx = pieza_x + rx;
                int ny = pieza_y + ry + 1;
                if (ny > 7 || (ny >= 0 && tablero[ny][nx])) colision = true;
            }

            if (colision) {
                for(int p=0; p<4; p++) {
                    int rx, ry;
                    obtener_pos_rotada(pieza_tipo, p, pieza_rot, &rx, &ry);
                    if(pieza_y + ry >= 0) tablero[pieza_y + ry][pieza_x + rx] = 1;
                }
                revisar_lineas();
                nueva_pieza();
            } else {
                pieza_y++;
            }
            last_fall = now;
        }

        // GAME OVER (Fila 6)
        for(int c=0; c<8; c++) {
            if(tablero[1][c]) {
                game_over = true;
                vTaskDelay(pdMS_TO_TICKS(2000));
                memset(tablero, 0, sizeof(tablero));
                lineas_completadas = 0; 
                color_verde = false;
                game_over = false;
                nueva_pieza();
            }
        }
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

void actualizar_matriz_task(void *pvParameters) {
    while (1) {
        if (!game_over) refrescar_pantalla();
        else vTaskDelay(pdMS_TO_TICKS(10));
    }
}

void app_main(void) {
    init_hw();
    nueva_pieza();
    xTaskCreatePinnedToCore(actualizar_matriz_task, "matriz", 2048, NULL, 5, NULL, 1);
    xTaskCreate(logica_juego_task, "juego", 2048, NULL, 1, NULL);
}
