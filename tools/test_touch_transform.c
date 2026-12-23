/* Prueba de la transformada superficie->frame del overlay táctil.
 * Compilar: cc -I src tools/test_touch_transform.c -o /tmp/test_touch && /tmp/test_touch */
#include <math.h>
#include <stdio.h>
#include <stdint.h>
#include "touch_overlay.h"

static int failures;
static void check(const char *name, float tx, float ty,
                  float vx, float vy, float vw, float vh,
                  float want_x, float want_y) {
  float fx, fy;
  BigRunTouchMapPoint(tx, ty, vx, vy, vw, vh, &fx, &fy);
  if (fabsf(fx - want_x) > 0.001f || fabsf(fy - want_y) > 0.001f) {
    printf("FALLO %s: (%f,%f) -> (%f,%f), esperaba (%f,%f)\n",
           name, tx, ty, fx, fy, want_x, want_y);
    failures++;
  } else {
    printf("ok %s -> (%f,%f)\n", name, fx, fy);
  }
}

int main(void) {
  /* Pantalla completa exacta 4:3: identidad. */
  check("exacto", 0.93f, 0.80f, 0, 0, 1, 1, 0.93f, 0.80f);
  /* Horizontal 2400x1080, frame 4:3 centrado: viewport 1440x1080,
   * vx=(2400-1440)/2/2400=0.2, vw=0.6. Botón A en frame (0.93,0.80)
   * se dibuja en superficie x=0.2+0.93*0.6=0.758. */
  check("pillarbox A", 0.758f, 0.80f, 0.2f, 0, 0.6f, 1, 0.93f, 0.80f);
  check("pillarbox cruceta", 0.2f + 0.11f * 0.6f, 0.62f,
        0.2f, 0, 0.6f, 1, 0.11f, 0.62f);
  /* Vertical 1080x2400, frame 4:3: viewport 1080x810,
   * vy=(2400-810)/2/2400=0.33125, vh=0.3375. */
  check("letterbox A", 0.93f, 0.33125f + 0.80f * 0.3375f,
        0, 0.33125f, 1, 0.3375f, 0.93f, 0.80f);
  /* Sin viewport conocido: identidad (primeros frames). */
  check("sin viewport", 0.5f, 0.5f, 0, 0, 0, 0, 0.5f, 0.5f);
  /* Toque en la banda negra: fuera del frame, no pulsa botones. */
  check("banda negra", 0.05f, 0.5f, 0.2f, 0, 0.6f, 1, -0.25f, 0.5f);
  /* Ventana completa: ancho del frame según aspecto (alto 224). */
  struct { int dw, dh, want; } fw_cases[] = {
    {2400, 1080, 426},  /* 20:9 teléfono */
    {1920, 1080, 340},  /* 16:9 */
    {1280, 960, 256},   /* 4:3 sin bandas */
    {1080, 2400, 256},  /* vertical: mínimo */
    {0, 0, 256},
  };
  for (unsigned i = 0; i < sizeof fw_cases / sizeof fw_cases[0]; i++) {
    int got = BigRunTouchFrameWidth(fw_cases[i].dw, fw_cases[i].dh);
    if (got != fw_cases[i].want) {
      printf("FALLO frame_width %dx%d: %d, esperaba %d\n",
             fw_cases[i].dw, fw_cases[i].dh, got, fw_cases[i].want);
      failures++;
    } else printf("ok frame_width %dx%d -> %d\n",
                  fw_cases[i].dw, fw_cases[i].dh, got);
  }
  /* Simulación de toques: frame ancho 426x224 (20:9), viewport
   * completo. El dedo sobre el centro dibujado de cada botón por
   * defecto debe impactar; un dedo en el centro del juego, no. */
  struct { const char *id; float x, y, r; } btn[] = {
    {"up",0.100f,0.58f,0.075f},{"down",0.100f,0.86f,0.075f},
    {"left",0.045f,0.72f,0.075f},{"right",0.155f,0.72f,0.075f},
    {"a",0.930f,0.78f,0.085f},{"b",0.865f,0.89f,0.085f},
    {"x",0.930f,0.58f,0.075f},{"y",0.865f,0.69f,0.075f},
    {"l",0.060f,0.10f,0.065f},{"r",0.940f,0.10f,0.065f},
    {"select",0.42f,0.94f,0.055f},{"start",0.58f,0.94f,0.055f}};
  for (unsigned i = 0; i < sizeof btn / sizeof btn[0]; i++) {
    float fx, fy;
    BigRunTouchMapPoint(btn[i].x, btn[i].y, 0, 0, 1, 1, &fx, &fy);
    if (!BigRunTouchHitButton(fx, fy, btn[i].x, btn[i].y, btn[i].r,
                              1.0f, 426, 224)) {
      printf("FALLO toque centro %s\n", btn[i].id); failures++;
    }
    /* Sin recorte: el círculo entero dentro de la pantalla en x. */
    float rx = btn[i].r * 224.0f / 426.0f;
    if (btn[i].x - rx < 0 || btn[i].x + rx > 1) {
      printf("FALLO recorte %s\n", btn[i].id); failures++;
    }
  }
  printf("ok toques en centros + sin recorte (426x224)\n");
  if (BigRunTouchHitButton(0.5f, 0.5f, 0.930f, 0.78f, 0.085f,
                           1.0f, 426, 224)) {
    printf("FALLO centro del juego impacta A\n"); failures++;
  } else printf("ok centro del juego no impacta\n");
  /* Con viewport encajado (integer scaling/bandas): toque en la
   * superficie donde se dibuja A debe seguir impactando tras mapear. */
  {
    float vx = 0.05f, vw = 0.9f, fx, fy;
    float sx = vx + 0.930f * vw;
    BigRunTouchMapPoint(sx, 0.78f, vx, 0, vw, 1, &fx, &fy);
    if (!BigRunTouchHitButton(fx, fy, 0.930f, 0.78f, 0.085f,
                              1.0f, 426, 224)) {
      printf("FALLO toque con viewport encajado\n"); failures++;
    } else printf("ok toque con viewport encajado\n");
  }
  /* Barras de interfaz: MENU/EDIT movibles y barra de edición.
   * Centro y esquinas de lo dibujado impactan; fuera, no. */
  {
    struct { const char *id; float cx, cy; } bars[] = {
      {"MENU",0.5f,0.055f},{"EDIT",0.5f,0.17f},
      {"RESET",0.30f,0.33f},{"-",0.40f,0.33f},{"+",0.50f,0.33f},
      {"O-",0.60f,0.33f},{"O+",0.70f,0.33f},
      {"MENU movido",0.08f,0.05f},{"EDIT movido",0.92f,0.95f}};
    for (unsigned i = 0; i < sizeof bars / sizeof bars[0]; i++) {
      if (!BigRunTouchHitBar(bars[i].cx, bars[i].cy, bars[i].cx, bars[i].cy,
                             426, 224)) {
        printf("FALLO barra centro %s\n", bars[i].id); failures++;
      }
      float hw = 0.085f * 224.0f / 426.0f;
      if (!BigRunTouchHitBar(bars[i].cx + hw - 0.001f, bars[i].cy + 0.039f,
                             bars[i].cx, bars[i].cy, 426, 224)) {
        printf("FALLO barra esquina %s\n", bars[i].id); failures++;
      }
      if (BigRunTouchHitBar(bars[i].cx + hw + 0.02f, bars[i].cy,
                            bars[i].cx, bars[i].cy, 426, 224)) {
        printf("FALLO barra fuera %s\n", bars[i].id); failures++;
      }
    }
    printf("ok barras MENU/EDIT/edicion hit exacto\n");
  }
  /* Filas del menú: centro y mitad superior de cada fila de cada
   * sección (máx 8 items) deben dar esa fila; encima de la primera
   * y debajo de la última, -1. */
  for (int count = 1; count <= 8; count++)
    for (int row = 0; row < count; row++) {
      int cy = 46 + row * 15;
      if (BigRunMenuRowAt(cy, count) != row ||
          BigRunMenuRowAt(cy - 6, count) != row ||
          BigRunMenuRowAt(cy + 6, count) != row) {
        printf("FALLO fila menu count=%d row=%d\n", count, row); failures++;
      }
    }
  if (BigRunMenuRowAt(20, 6) != -1 || BigRunMenuRowAt(46 + 6 * 15, 6) != -1) {
    printf("FALLO fila menu fuera de rango\n"); failures++;
  } else printf("ok filas de menu (centro y bordes)\n");
  /* Submenu de estados: 9 filas (guardar 1-4, cargar 1-4, volver),
   * centros y bordes impactan su fila; fuera, -1. Y el gesto tactil
   * SEL+R nunca llega al host (abriria su modal sin salida tactil),
   * sin tocar SEL o R por separado ni el resto de botones. */
  for (int row = 0; row < 9; row++) {
    int cy = 46 + row * 15;
    if (BigRunMenuRowAt(cy, 9) != row || BigRunMenuRowAt(cy - 6, 9) != row ||
        BigRunMenuRowAt(cy + 6, 9) != row || BigRunStatesRowAction(row) != row) {
      printf("FALLO fila estados row=%d\n", row); failures++;
    }
  }
  if (BigRunStatesRowAction(9) != -1 || BigRunStatesRowAction(-1) != -1 ||
      BigRunMenuRowAt(46 + 9 * 15, 9) != -1)
    { printf("FALLO estados fuera de rango\n"); failures++; }
  else printf("ok filas submenu estados (9, con VOLVER)\n");
  if (BigRunTouchStripStateGesture(0x804) != 0x004 ||
      BigRunTouchStripStateGesture(0x800) != 0x800 ||
      BigRunTouchStripStateGesture(0x004) != 0x004 ||
      BigRunTouchStripStateGesture(0xFFF) != (0xFFF & ~0x800u))
    { printf("FALLO gesto SEL+R tactil\n"); failures++; }
  else printf("ok gesto SEL+R tactil bloqueado, resto intacto\n");
  { uint64_t ids[] = {7, 9, UINT64_MAX};
    if (!BigRunTouchIdIgnored(7, ids, 3) || BigRunTouchIdIgnored(8, ids, 3) ||
        !BigRunTouchIdIgnored(UINT64_MAX, ids, 3) ||
        BigRunTouchIdIgnored(7, ids, 0))
      { printf("FALLO dedos ignorados tras cerrar\n"); failures++; }
    else printf("ok dedos fantasma ignorados hasta soltar\n"); }
  /* Confirmacion de slots: sobrescribir ocupado y cargar ocupado
   * piden confirmacion; guardar en vacio no; cargar vacio solo avisa.
   * Dialogo: filas SI/CANCELAR, defecto CANCELAR. */
  if (BigRunConfirmNeeded(0, 1) != 1 || BigRunConfirmNeeded(0, 0) != 0 ||
      BigRunConfirmNeeded(1, 1) != 1 || BigRunConfirmNeeded(1, 0) != 0)
    { printf("FALLO confirmacion necesaria\n"); failures++; }
  else printf("ok confirmacion solo sobrescribir/cargar ocupado\n");
  if (BigRunConfirmRowAt(118) != 0 || BigRunConfirmRowAt(111) != 0 ||
      BigRunConfirmRowAt(125) != 0 || BigRunConfirmRowAt(136) != 1 ||
      BigRunConfirmRowAt(129) != 1 || BigRunConfirmRowAt(143) != 1 ||
      BigRunConfirmRowAt(90) != -1 || BigRunConfirmRowAt(160) != -1 ||
      BIGRUN_CONFIRM_DEFAULT != 1)
    { printf("FALLO filas dialogo confirmacion\n"); failures++; }
  else printf("ok dialogo confirmacion (defecto CANCELAR)\n");
  /* Autoguardado: solo activo, partida en marcha y sin oferta de
   * continuar pendiente. */
  if (!BigRunAutosaveShouldSave(1, 600, 0) ||
      BigRunAutosaveShouldSave(0, 600, 0) ||
      BigRunAutosaveShouldSave(1, 10, 0) ||
      BigRunAutosaveShouldSave(1, 600, 1))
    { printf("FALLO autoguardado deberia guardar\n"); failures++; }
  else printf("ok autoguardado (activo/en marcha/sin oferta)\n");
  /* Pantalla completa: alternar repetidamente entra y sale, estado
   * sincronizado con lo solicitado (el fallo: entraba y no volvia). */
  { int fs = 1;
    for (int i = 0; i < 6; i++) {
      fs = BigRunFullscreenToggle(fs);
      if (fs != (i % 2 == 0 ? 0 : 1))
        { printf("FALLO toggle pantalla completa paso %d\n", i); failures++; }
    }
    if (BigRunFullscreenToggle(0) != 1 || BigRunFullscreenToggle(1) != 0)
      { printf("FALLO toggle pantalla completa base\n"); failures++; }
    else printf("ok pantalla completa entra/sale repetidamente\n"); }
  /* Android sin doble pacing: vsync del presentador a 0, manda el
   * timer del host. Log perf cada 300 frames. */
  if (BigRunAndroidVsyncInterval() != 0 || BigRunPerfLogDue(299) ||
      !BigRunPerfLogDue(300) ||
      BigRunPerfIntervalIsGap(16666666ull) ||
      !BigRunPerfIntervalIsGap(1000000000ull))
    { printf("FALLO vsync Android / log perf\n"); failures++; }
  else printf("ok Android vsync=0 (timer manda), log cada 300\n");
  /* Desacople: tarde recuperable = solo logica; a tiempo o deuda
   * enorme (pausa/carga) = frame normal con presentacion. */
  if (BigRunLogicOnlyFrame(0.0, 60.0988) ||
      BigRunLogicOnlyFrame(0.002, 60.0988) ||
      !BigRunLogicOnlyFrame(0.008, 60.0988) ||
      !BigRunLogicOnlyFrame(0.1, 60.0988) ||
      BigRunLogicOnlyFrame(1.0, 60.0988))
    { printf("FALLO desacople logica/presentacion\n"); failures++; }
  else printf("ok desacople: tarde=solo logica, pausa=normal\n");
  printf(failures ? "%d FALLOS\n" : "TODO OK\n", failures);
  return failures != 0;
}
