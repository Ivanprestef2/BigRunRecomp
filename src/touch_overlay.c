/* BigRunRecomp: overlay táctil movible + monitor FPS.
 *
 * Arquitectura: código del título enganchado a dos hooks existentes,
 * sin tocar el framework ni interferir con launcher/mando/teclado:
 *  - RtlGameInfo.frame_begin: sondea dedos SDL (multitáctil real) y
 *    ratón (prueba en escritorio) y ORa la máscara al pad 1. El resto
 *    de fuentes (teclado, mando físico) sigue intacto.
 *  - SnesDesktopHostGame.draw_frame: compone el campo PPU y dibuja
 *    botones semitransparentes + FPS encima.
 *
 * Modo edición: botón EDIT (arriba, centro). Arrastrar mueve cada
 * botón; RESET restaura el diseño; -/+ ajustan tamaño; O-/O+ la
 * opacidad; DONE guarda en touch.ini (junto al ejecutable/cwd, o
 * BIGRUN_TOUCH_CONFIG). Posiciones normalizadas 0..1.
 *
 * Activación: SOLO Android por defecto. En PC el overlay y las
 * barras MENU/EDIT no aparecen (el menú de pausa es con ESC); solo
 * BIGRUN_TOUCH=1 explicito los activa para pruebas. Un enabled=1
 * viejo en touch.ini NO los enciende en PC. FPS visible por defecto, BIGRUN_FPS=0 lo
 * apaga, F10 lo alterna en juego.
 */
#include "touch_overlay.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef SDL_MAIN_HANDLED
#define SDL_MAIN_HANDLED 1
#endif
#include "desktop/sdl_compat.h"
#include "desktop/display_layout.h" /* SnesDisplayViewport */
#include "config.h" /* g_config: integer scaling vs viewport completo */
#include "desktop/hires_present.h" /* SnesHiresField: pseudo-hi-res */

/* Bits del pad SNES (mismo orden que el framework). */
enum {
  PAD_B = 0x001, PAD_Y = 0x002, PAD_SELECT = 0x004, PAD_START = 0x008,
  PAD_UP = 0x010, PAD_DOWN = 0x020, PAD_LEFT = 0x040, PAD_RIGHT = 0x080,
  PAD_A = 0x100, PAD_X = 0x200, PAD_L = 0x400, PAD_R = 0x800
};

typedef struct {
  const char *id;
  const char *label;
  uint16_t bit;
  float x, y;      /* centro normalizado */
  float r;         /* radio normalizado (sobre el ancho) */
  int pressed;
} TouchButton;

/* Diseño por defecto en las bandas laterales (pantalla completa):
 * cruceta izquierda (arriba/abajo = marchas), A/B/X/Y derecha.
 * x/y normalizados a la VENTANA; r como fracción del ALTO. */
static TouchButton g_btn[] = {
  {"up",     "^",  PAD_UP,     0.100f,0.58f, 0.075f, 0},
  {"down",   "v",  PAD_DOWN,   0.100f,0.86f, 0.075f, 0},
  {"left",   "<",  PAD_LEFT,   0.045f,0.72f, 0.075f, 0},
  {"right",  ">",  PAD_RIGHT,  0.155f,0.72f, 0.075f, 0},
  {"a",      "A",  PAD_A,      0.930f,0.78f, 0.085f, 0},
  {"b",      "B",  PAD_B,      0.865f,0.89f, 0.085f, 0},
  {"x",      "X",  PAD_X,      0.930f,0.58f, 0.075f, 0},
  {"y",      "Y",  PAD_Y,      0.865f,0.69f, 0.075f, 0},
  {"l",      "L",  PAD_L,      0.060f,0.10f, 0.065f, 0},
  {"r",      "R",  PAD_R,      0.940f,0.10f, 0.065f, 0},
  {"select", "SEL",PAD_SELECT, 0.42f, 0.94f, 0.055f, 0},
  {"start",  "STA",PAD_START,  0.58f, 0.94f, 0.055f, 0},
};
#define NBTN (int)(sizeof(g_btn) / sizeof(g_btn[0]))
static TouchButton g_default[sizeof(g_btn) / sizeof(g_btn[0])];

static int g_init, g_enabled, g_fps_on = 1, g_edit;
static int g_touch_allowed; /* Android, o PC con BIGRUN_TOUCH=1 */
static float g_scale = 1.0f, g_opacity = 0.45f;
static uint16_t g_mask;
static int g_drag = -1;          /* botón arrastrado en edición */
static float g_menu_x = 0.5f, g_menu_y = 0.055f;   /* barra MENU movible */
static float g_edit_x = 0.5f, g_edit_y = 0.17f;    /* barra EDIT movible */
static int g_drag_bar = -1;      /* 0=MENU, 1=EDIT arrastrándose */
static float g_drag_start_x, g_drag_start_y;
static int g_drag_moved;
static uint64_t g_drag_finger;
static int g_prev_edit_touch, g_prev_f10, g_prev_menu_touch;
/* Menú de pausa por secciones (ESC / botón MENU). */
static int g_menu_open, g_menu_section, g_menu_item, g_pause_sync;
/* Submenu propio de estados dentro de la pausa. NO abrir el navegador
 * modal del host (F11/Select+R): su PumpOverlayEvents solo escucha
 * teclado y mando fisico, el overlay tactil no se sondea ni se dibuja
 * durante ese bucle, y en el cel sin mando no habia forma de salir
 * (reporte de Ivan 2026-12-22). Aqui guardar/cargar/volver es tactil,
 * raton, teclado y mando, y MENU/ESC/atras siempre salen. */
static int g_states_open, g_states_item;
static char g_states_status[48];
/* Confirmacion propia (sobrescribir/cargar): dialogo tactil/teclado/
 * mando dentro de la pausa, sin modal del host. Seleccion por defecto
 * CANCELAR. g_confirm_kind: 1=guardar, 2=cargar. */
static int g_confirm_open, g_confirm_kind, g_confirm_slot, g_confirm_item;
/* Autoguardado al salir (archivo propio autosave.sav junto a los
 * slots, nunca pisa los manuales 1-4) + oferta de continuar al
 * arrancar. Sin SRAM en el cartucho, esto es el "seguir donde ibas". */
static int g_autosave_on = 1;
static int g_frames_seen;
static int g_continue_offer;      /* dialogo al arrancar, sin resolver */
static int g_continue_item;
static char g_menu_status[64];
/* Pantalla completa solicitada y persistida (immersive en Android).
 * Alternar invierte SIEMPRE este estado y lo aplica en ambos sentidos;
 * antes era una tecla sintetica Alt+Enter al host y tras entrar ya no
 * se podia volver (desincronia SDL/Android/UI, reporte de Ivan). */
#ifdef __ANDROID__
static int g_fullscreen_on = 1;
#else
static int g_fullscreen_on;
#endif
static SDL_Window *g_window;
/* API del framework (common_rtl.h / snes_savestate_menu.h), declarada
 * aqui para no arrastrar cabeceras pesadas al overlay. */
void RtlSaveLoad(int cmd, int slot);            /* 1=guardar 2=cargar */
void RtlSaveSlotPath(int slot, char *buf, size_t buflen);
void RtlEnsureSaveDir(void);
bool RtlSaveSnapshot(const char *filename);
bool RtlLoadSnapshot(const char *filename);
void RtlAudioResetDelivery(void);
int snes_savestate_menu_write_slot(int slot);   /* guarda + miniatura */
#ifdef __ANDROID__
/* Puente Java: immersive real (barras sistema/nav + notch) en
 * launcher y juego, persistido en SharedPreferences. */
void BigRunAndroidSetImmersive(int on);
int BigRunAndroidGetImmersive(void);   /* -1 = sin respuesta */
#endif
static int autosave_exists(void);
static int autosave_save(const char *why);
static int autosave_load(void);
static void apply_fullscreen(void);
static bool SDLCALL BigRunLifecycleWatch(void *userdata, SDL_Event *event);
static void states_activate(int row);
static void BigRunConfirmActivate(int item);
static uint64_t g_menu_after_ms;
static int g_states_after; /* BIGRUN_STATES + MENU_AFTER_SEC: captura */
static char g_states_auto[64]; /* BIGRUN_STATES_AUTO=0,4 : smoke VM */
static int g_states_auto_step, g_states_auto_wait;
/* FPS */
static uint32_t g_fps_frames;
static uint64_t g_fps_last_ms; /* SDL_GetTicks() devuelve Uint64 en SDL3 */
static int g_fps_value;
/* Log periodico de rendimiento (Android por defecto, BIGRUN_PERF_LOG=0
 * lo apaga; en PC solo con =1): una linea cada ~300 frames con
 * intervalo medio/maximo entre frame_begin, tiempo de dibujo del
 * overlay, fps, refresco y ventana, para adb logcat -s BigRunRecomp
 * si la oscilacion de fps sigue en el telefono. */
#ifdef __ANDROID__
static int g_perf_log = 1;
#else
static int g_perf_log;
#endif
static uint64_t g_perf_last_ns, g_perf_interval_sum_ns;
static uint64_t g_perf_interval_max_ns, g_perf_draw_sum_ns;
static uint64_t g_perf_draw_max_ns;
static int g_perf_frames, g_perf_draws;
static int g_frame_w, g_frame_h; /* definidos con inicializador abajo */
/* Log perf tambien a archivo (prefpath/bigrun-perf.log, tope ~256 KB
 * con rotacion simple) para exportarlo desde el menu sin PC/adb. */
static void perf_log_line(const char *line) {
  SDL_Log("%s", line);
  static char path[1024];
  if (!path[0]) {
    char *pref = SDL_GetPrefPath("BigRunRecomp", "BigRun");
    if (pref) { snprintf(path, sizeof path, "%sbigrun-perf.log", pref); SDL_free(pref); }
    else snprintf(path, sizeof path, "bigrun-perf.log");
  }
  FILE *f = fopen(path, "a");
  if (!f) return;
  fseek(f, 0, SEEK_END);
  if (ftell(f) > 262144) { fclose(f); f = fopen(path, "w"); if (!f) return; }
  fprintf(f, "%s\n", line);
  fclose(f);
}
static void perf_log_frame_begin(void) {
  if (!g_perf_log) return;
  uint64_t now = SDL_GetTicksNS();
  if (g_perf_last_ns && now > g_perf_last_ns &&
      BigRunPerfIntervalIsGap(now - g_perf_last_ns)) {
    { char line[160];
      snprintf(line, sizeof line,
               "BigRunRecomp perf: evento=hueco_pausa_o_carga ms=%.1f",
               (double)(now - g_perf_last_ns) / 1e6);
      perf_log_line(line); }
    g_perf_interval_sum_ns = g_perf_interval_max_ns = 0;
    g_perf_draw_sum_ns = g_perf_draw_max_ns = 0;
    g_perf_frames = g_perf_draws = 0;
  } else if (g_perf_last_ns && now > g_perf_last_ns) {
    uint64_t interval = now - g_perf_last_ns;
    g_perf_interval_sum_ns += interval;
    if (interval > g_perf_interval_max_ns) g_perf_interval_max_ns = interval;
    g_perf_frames++;
  }
  g_perf_last_ns = now;
  if (!BigRunPerfLogDue(g_perf_frames)) return;
  double avg_ms = g_perf_frames
      ? (double)g_perf_interval_sum_ns / (double)g_perf_frames / 1e6 : 0;
  double draw_ms = g_perf_draws
      ? (double)g_perf_draw_sum_ns / (double)g_perf_draws / 1e6 : 0;
  int win_w = 0, win_h = 0;
  float refresh = 0;
  if (g_window) {
    SDL_GetWindowSize(g_window, &win_w, &win_h);
    const SDL_DisplayMode *mode =
        SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(g_window));
    if (mode) refresh = mode->refresh_rate;
  }
  { char line[320];
    snprintf(line, sizeof line,
             "BigRunRecomp perf: frames=%d intervalo_ms=%.2f max_ms=%.2f "
             "fps=%.1f overlay_ms=%.3f overlay_max_ms=%.3f "
             "refresh=%.1f ventana=%dx%d frame=%dx%d",
             g_perf_frames, avg_ms,
             (double)g_perf_interval_max_ns / 1e6,
             avg_ms > 0 ? 1000.0 / avg_ms : 0, draw_ms,
             (double)g_perf_draw_max_ns / 1e6, (double)refresh,
             win_w, win_h, g_frame_w, g_frame_h);
    perf_log_line(line); }
  g_perf_interval_sum_ns = g_perf_interval_max_ns = 0;
  g_perf_draw_sum_ns = g_perf_draw_max_ns = 0;
  g_perf_frames = g_perf_draws = 0;
}

static const char *config_path(void) {
  const char *p = getenv("BIGRUN_TOUCH_CONFIG");
  if (p && *p) return p;
  /* En Android el cwd no es una ruta escribible fiable: sin esto,
   * touch.ini no se guardaba nunca y cada arranque partía de cero
   * (o de un touch.ini viejo con enabled=0 sin forma de reactivar).
   * SDL_GetPrefPath da el almacenamiento interno de la app. */
  static char path[1024];
  if (!path[0]) {
    char *pref = SDL_GetPrefPath("BigRunRecomp", "BigRun");
    if (pref) {
      snprintf(path, sizeof path, "%stouch.ini", pref);
      SDL_free(pref);
    } else {
      snprintf(path, sizeof path, "touch.ini");
    }
  }
  return path;
}

static void save_config(void) {
  FILE *f = fopen(config_path(), "w");
  if (!f) return;
  fprintf(f, "# BigRunRecomp controles tactiles (posiciones 0..1)\n");
  fprintf(f, "layout=2\nenabled=%d\nfps=%d\nscale=%.3f\nopacity=%.3f\n",
          g_enabled, g_fps_on, g_scale, g_opacity);
  fprintf(f, "autosave=%d\nfullscreen=%d\n", g_autosave_on, g_fullscreen_on);
  for (int i = 0; i < NBTN; i++)
    fprintf(f, "%s=%.4f,%.4f\n", g_btn[i].id, g_btn[i].x, g_btn[i].y);
  fprintf(f, "menubar=%.4f,%.4f\neditbar=%.4f,%.4f\n",
          g_menu_x, g_menu_y, g_edit_x, g_edit_y);
  fclose(f);
}

static void load_config(void) {
  FILE *f = fopen(config_path(), "r");
  if (!f) f = fopen("touch.ini", "r"); /* migración de versiones previas */
  if (!f) return;
  char line[160];
  int layout = 0;
  /* Primera pasada: layout=2 = posiciones de ventana completa. Un
   * touch.ini viejo (coords dentro del 4:3) conserva ajustes pero no
   * posiciones: se parte del diseño en bandas. */
  while (fgets(line, sizeof line, f))
    if (sscanf(line, "layout=%d", &layout) == 1) break;
  rewind(f);
  while (fgets(line, sizeof line, f)) {
    char key[32]; float a, b;
    if (sscanf(line, "enabled=%d", &g_enabled) == 1) continue;
    if (sscanf(line, "fps=%d", &g_fps_on) == 1) continue;
    if (sscanf(line, "scale=%f", &g_scale) == 1) continue;
    if (sscanf(line, "opacity=%f", &g_opacity) == 1) continue;
    if (sscanf(line, "autosave=%d", &g_autosave_on) == 1) continue;
    if (sscanf(line, "fullscreen=%d", &g_fullscreen_on) == 1) continue;
    if (layout >= 2 && sscanf(line, "%31[^=]=%f,%f", key, &a, &b) == 3) {
      if (!strcmp(key, "menubar")) { g_menu_x = a; g_menu_y = b; }
      else if (!strcmp(key, "editbar")) { g_edit_x = a; g_edit_y = b; }
      else for (int i = 0; i < NBTN; i++)
        if (!strcmp(key, g_btn[i].id)) { g_btn[i].x = a; g_btn[i].y = b; }
    }
  }
  fclose(f);
}

static void init_once(void) {
  if (g_init) return;
  g_init = 1;
  memcpy(g_default, g_btn, sizeof g_btn);
#ifdef __ANDROID__
  g_enabled = 1;
  g_touch_allowed = 1;
#endif
  load_config();
  const char *e = getenv("BIGRUN_TOUCH");
  if (e && *e) {
    g_enabled = atoi(e) != 0;
#ifndef __ANDROID__
    g_touch_allowed = g_enabled; /* PC: solo con BIGRUN_TOUCH=1 */
#endif
  }
  if (!g_touch_allowed) { g_enabled = 0; g_edit = 0; }
  e = getenv("BIGRUN_MENU");
  if (e && *e && atoi(e)) { g_menu_open = 1; g_pause_sync = 1; }
  e = getenv("BIGRUN_MENU_AFTER_SEC");  /* prueba/captura: abrir tras N s */
  if (e && *e) g_menu_after_ms = SDL_GetTicks() + (uint64_t)atoi(e) * 1000;
  e = getenv("BIGRUN_STATES");  /* prueba/captura: abrir submenu estados */
  if (e && *e && atoi(e)) {
    if (getenv("BIGRUN_MENU_AFTER_SEC")) g_states_after = 1;
    else { g_menu_open = 1; g_pause_sync = 1; g_states_open = 1; }
  }
  e = getenv("BIGRUN_STATES_AUTO");
  if (e && *e) snprintf(g_states_auto, sizeof g_states_auto, "%s", e);
  e = getenv("BIGRUN_MENU_SECTION");
  if (e && *e) g_menu_section = atoi(e);
  e = getenv("BIGRUN_FPS");
  if (e && *e) g_fps_on = atoi(e) != 0;
  e = getenv("BIGRUN_AUTOSAVE");   /* prueba: 0 apaga el autoguardado */
  if (e && *e) g_autosave_on = atoi(e) != 0;
  e = getenv("BIGRUN_PERF_LOG");   /* Android: 0 apaga el log perf */
  if (e && *e) g_perf_log = atoi(e) != 0;
#ifdef __ANDROID__
  /* La preferencia Java manda en Android: es la que aplica immersive
   * en el launcher antes de que el nativo lea touch.ini. */
  { int imm = BigRunAndroidGetImmersive();
    if (imm >= 0) g_fullscreen_on = imm; }
#endif
  if (g_scale < 0.6f) g_scale = 0.6f;
  if (g_scale > 1.8f) g_scale = 1.8f;
  if (g_opacity < 0.15f) g_opacity = 0.15f;
  if (g_opacity > 0.9f) g_opacity = 0.9f;
  /* TERMINATING / WILL_ENTER_BACKGROUND deben tratarse en un event
   * watch (SDL no garantiza entregarlos por la cola normal): ahi se
   * autoguardara antes de que Android mate o congele el proceso. */
  SDL_AddEventWatch(BigRunLifecycleWatch, NULL);
}

/* Presentación a ventana completa estilo VRally3: con el overlay
 * activo, prepare_frame ensancha el frame presentado al aspecto de la
 * ventana (alto fijo 224, PAR 7/6 del 4:3 fiel) y draw_frame compone
 * el juego 256x224 centrado con bandas laterales donde viven los
 * botones. Sin overlay, frame 256x224 exacto como antes. */
static int g_frame_w = 256, g_frame_h = 224;
static int wide_mode(void) {
  init_once();
  /* Frame ancho solo donde vive el overlay (Android/BIGRUN_TOUCH=1).
   * En PC el menu pausa va en el frame 256x224 fiel: si se ensancha,
   * el presentador estira menu e interfaz al aspecto de la ventana. */
  return g_touch_allowed && (g_enabled || g_menu_open);
}
void BigRunTouchPrepareFrame(int drawable_w, int drawable_h,
                             int *frame_w, int *frame_h) {
  if (!frame_w || !frame_h) return;
  *frame_w = 256; *frame_h = 224;
  if (!wide_mode() || drawable_w <= 0 || drawable_h <= 0) {
    g_frame_w = 256; g_frame_h = 224; return;
  }
  int fw = BigRunTouchFrameWidth(drawable_w, drawable_h);
  *frame_w = fw; *frame_h = 224;
  g_frame_w = fw; g_frame_h = 224;
}
static int game_x(void) { return (g_frame_w - 256) / 2; }
/* Viewport presentado real como fracciones de la ventana. Se registra
 * en compute_viewport y el tacto lo deshace: si el presentador encaja
 * el frame con bandas (integer scaling, aspecto elegido), el dedo
 * sigue coincidiendo con el botón dibujado. */
static float g_vp_x, g_vp_y, g_vp_w, g_vp_h;
void BigRunTouchComputeViewport(int frame_w, int frame_h,
                                int drawable_w, int drawable_h,
                                struct SnesDisplayViewport *viewport) {
  (void)frame_w; (void)frame_h;
  if (!viewport || drawable_w <= 0 || drawable_h <= 0) return;
  if (wide_mode()) {
    /* El frame ya tiene el aspecto de la ventana: viewport completo,
     * sin letterbox del presentador. El 4:3 fiel lo compone draw_frame. */
    viewport->x = 0; viewport->y = 0;
    viewport->width = drawable_w; viewport->height = drawable_h;
  }
  g_vp_x = (float)viewport->x / (float)drawable_w;
  g_vp_y = (float)viewport->y / (float)drawable_h;
  g_vp_w = (float)viewport->width / (float)drawable_w;
  g_vp_h = (float)viewport->height / (float)drawable_h;
}
/* Aplica el estado solicitado en AMBOS sentidos y deja la UI
 * sincronizada con lo pedido: SDL fullscreen + immersive Java en
 * Android (barras y notch), SDL fullscreen en PC. Al salir, el
 * viewport se recalcula solo (prepare/compute en cada frame) y el
 * tacto deshace el encaje real, sin atasco. */
static void apply_fullscreen(void) {
  init_once();
  if (g_window) SDL_SetWindowFullscreen(g_window, g_fullscreen_on != 0);
#ifdef __ANDROID__
  BigRunAndroidSetImmersive(g_fullscreen_on);
#endif
  SDL_Log("BigRunRecomp pantalla completa: %s",
          g_fullscreen_on ? "SI (immersive)" : "NO (barras visibles)");
}

/* Cursor PC siempre visible: el host lo oculta con la ventana del
 * juego enfocada (solo lo muestra en sus paneles modales), y nuestro
 * menu de pausa/launcher necesitan ver que se toca. El host cachea
 * su estado, asi que mostrarlo aqui no pelea con el. En Android no
 * hay cursor que mostrar. */
static void show_pc_cursor(void) {
#ifndef __ANDROID__
  SDL_ShowCursor();
#endif
}

void BigRunAttachWindow(struct SDL_Window *window) {
  init_once();
  show_pc_cursor();
  g_window = window;
  /* El presentador aplica integer scaling DESPUÉS de compute_viewport:
   * con el frame ancho del overlay eso encoge la imagen con bandas y
   * desalinea tacto y dibujo. El overlay manda: viewport completo. */
  if (wide_mode() && g_config.integer_scaling) {
    g_config.integer_scaling = false;
    g_config_dirty = true;
  }
#ifdef __ANDROID__
  /* El hint del launcher no sobrevive al SDL_Quit entre launcher y juego:
   * sin él, SDL pide FULL_USER al crear esta ventana resizable y el juego
   * arranca en vertical si el teléfono está en vertical. Forzamos aquí
   * horizontal y pantalla completa; MainActivity también lo impone. */
  SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
  /* Respeta lo persistido: si Ivan dejo pantalla completa en NO, el
   * juego arranca con barras; si SI, immersive. Antes se forzaba
   * siempre y el toggle no podia volver a la normalidad. */
  apply_fullscreen();
#else
  if (window) {
    /* Sincroniza la UI con el estado real al adjuntar (PC). */
    g_fullscreen_on =
        (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) != 0;
  }
#endif
}
/* Tacto normalizado a la ventana -> coords del frame presentado,
 * deshaciendo el encaje real del presentador (viewport registrado).
 * Con viewport completo es identidad; con bandas, corrige el desfase
 * que hacía que los botones no respondieran donde se tocaban. */
static void map_surface_point(float tx, float ty, float *fx, float *fy) {
  BigRunTouchMapPoint(tx, ty, g_vp_x, g_vp_y, g_vp_w, g_vp_h, fx, fy);
}

/* Puntos de contacto en coords del FRAME: dedos SDL + ratón. El tacto
 * viene normalizado a la ventana; se deshace el letterbox del
 * presentador para que el dedo coincida con el botón dibujado. */
typedef struct { float x, y; uint64_t id; } Point;
/* Dedos seguidos por eventos (FINGER_DOWN/MOTION/UP en handle_event).
 * Doble vía con el sondeo SDL_GetTouchFingers: en el teléfono de Ivan
 * los controles dejaron de responder tras la iteración de pantalla
 * completa; si el sondeo no enumera el dispositivo táctil, los
 * eventos sí llegan y el overlay sigue funcionando. */
static Point g_event_fingers[16];
static int g_event_finger_count;
static int g_touch_logged;
static int g_event_touch_seen; /* ya llegaron dedos por evento */
static uint64_t g_ignore_ids[16];
static int g_ignore_count;
static void event_finger_update(uint64_t id, float x, float y, int down) {
  if (down) g_event_touch_seen = 1;
  for (int i = 0; i < g_event_finger_count; i++) {
    if (g_event_fingers[i].id != id) continue;
    if (down) { g_event_fingers[i].x = x; g_event_fingers[i].y = y; }
    else g_event_fingers[i] = g_event_fingers[--g_event_finger_count];
    return;
  }
  if (down && g_event_finger_count < 16) {
    g_event_fingers[g_event_finger_count].x = x;
    g_event_fingers[g_event_finger_count].y = y;
    g_event_fingers[g_event_finger_count].id = id;
    g_event_finger_count++;
    if (!g_touch_logged) {
      g_touch_logged = 1;
      SDL_Log("BigRunRecomp tactil: primer dedo por evento en %.3f,%.3f "
              "(enabled=%d frame=%dx%d vp=%.3f,%.3f %.3fx%.3f)",
              x, y, g_enabled, g_frame_w, g_frame_h,
              g_vp_x, g_vp_y, g_vp_w, g_vp_h);
    }
  }
}
static int collect_points(Point *pts, int max) {
  int n = 0;
  for (int i = 0; i < g_event_finger_count && n < max; i++) {
    map_surface_point(g_event_fingers[i].x, g_event_fingers[i].y,
                      &pts[n].x, &pts[n].y);
    pts[n].id = g_event_fingers[i].id; n++;
  }
  /* Sin asignaciones por frame: SDL_GetTouchDevices/Fingers asignan
   * listas que hay que liberar cada frame. En cuanto un dedo llega
   * por evento, esa via es la fiable y el sondeo sobra; solo se
   * sondea si nunca llego ningun evento tactil (respaldo). */
  int ndev = 0;
  SDL_TouchID *devs = g_event_touch_seen ? NULL
                                         : SDL_GetTouchDevices(&ndev);
  for (int d = 0; d < ndev && n < max; d++) {
    int nf = 0;
    SDL_Finger **fingers = SDL_GetTouchFingers(devs[d], &nf);
    for (int i = 0; i < nf && n < max; i++)
      if (fingers[i]) {
        int dup = 0;
        for (int j = 0; j < n; j++)
          if (pts[j].id == (uint64_t)fingers[i]->id) dup = 1;
        if (dup) continue;
        map_surface_point(fingers[i]->x, fingers[i]->y,
                          &pts[n].x, &pts[n].y);
        pts[n].id = (uint64_t)fingers[i]->id; n++;
      }
    SDL_free(fingers);
  }
  SDL_free(devs);
#ifndef __ANDROID__
  /* Ratón: permite probar/editar en escritorio sin pantalla táctil.
   * En Android no se sondea: no hay cursor y es trabajo por frame. */
  float mx = 0, my = 0;
  SDL_MouseButtonFlags mouse = SDL_GetMouseState(&mx, &my);
  SDL_Window *win = SDL_GetKeyboardFocus();
  if ((mouse & SDL_BUTTON_LMASK) && win && n < max) {
    int w = 0, h = 0;
    SDL_GetWindowSize(win, &w, &h);
    if (w > 0 && h > 0) {
      map_surface_point(mx / (float)w, my / (float)h,
                        &pts[n].x, &pts[n].y);
      pts[n].id = UINT64_MAX; n++;
    }
  }
#endif
  return n;
}

static int hit(const TouchButton *b, float x, float y, float aspect) {
  (void)aspect;
  return BigRunTouchHitButton(x, y, b->x, b->y, b->r, g_scale,
                              g_frame_w, g_frame_h);
}

static void poll(void) {
  init_once();
  if (g_menu_after_ms && SDL_GetTicks() >= g_menu_after_ms) {
    g_menu_after_ms = 0; g_menu_open = 1; g_pause_sync = 1;
    if (g_states_after) { g_states_open = 1; g_states_after = 0; }
  }
  if (g_states_auto[0] && g_menu_open && g_states_open &&
      ++g_states_auto_wait >= 20) {
    g_states_auto_wait = 0;
    const char *p = g_states_auto + g_states_auto_step;
    if (*p >= '0' && *p <= '8') {
      SDL_Log("BigRunRecomp estados AUTO fila %c", *p);
      states_activate(*p - '0');
      g_states_auto_step += 2; /* digito + coma */
    } else if (*p == 'C' || *p == 'X') {   /* confirmar / cancelar */
      SDL_Log("BigRunRecomp estados AUTO %s", *p == 'C' ? "CONFIRMAR" : "CANCELAR");
      if (g_confirm_open) {
        BigRunConfirmActivate(*p == 'C' ? 0 : 1);
      }
      g_states_auto_step += 2;
    } else if (*p == 'Q') {                /* salir limpio (autoguardado) */
      SDL_Log("BigRunRecomp estados AUTO SALIR");
      autosave_save("salir (auto)");
      SDL_Event e; SDL_zero(e); e.type = SDL_EVENT_QUIT; SDL_PushEvent(&e);
      g_states_auto[0] = 0;
    } else g_states_auto[0] = 0;
  }
  /* F10 alterna el monitor FPS. */
  const bool *keys = SDL_GetKeyboardState(NULL); /* SDL3: const bool* */
  int f10 = keys && keys[SDL_SCANCODE_F10];
  if (f10 && !g_prev_f10) { g_fps_on = !g_fps_on; save_config(); }
  g_prev_f10 = f10;
  /* El menú debe abrirse también sin overlay táctil (escritorio). */

  /* En PC sin menú abierto no hay nada que sondear: collect_points
   * asignaba/liberaba la lista de dispositivos táctiles SDL cada
   * frame aunque el overlay esté oculto. Los clics del menú llegan
   * por eventos; el sondeo solo hace falta con overlay o menú. */
  Point pts[16];
  int n = (g_touch_allowed || g_menu_open) ? collect_points(pts, 16) : 0;
  if (g_ignore_count) {
    /* Podar ids ya soltados segun el sondeo CRUDO, luego filtrar. */
    int iw = 0;
    for (int i = 0; i < g_ignore_count; i++) {
      int alive = 0;
      for (int j = 0; j < n; j++) if (pts[j].id == g_ignore_ids[i]) alive = 1;
      if (alive) g_ignore_ids[iw++] = g_ignore_ids[i];
    }
    g_ignore_count = iw;
    int w = 0;
    for (int i = 0; i < n; i++)
      if (!BigRunTouchIdIgnored(pts[i].id, g_ignore_ids, g_ignore_count))
        pts[w++] = pts[i];
    n = w;
  }
  const float aspect = (float)g_frame_w / (float)g_frame_h;

  /* Botón MENU (movible en EDIT): abre/cierra el menú de pausa.
   * En modo edición no abre: se arrastra como un botón más. */
  int menu_touch = 0;
  for (int i = 0; i < n; i++)
    if (BigRunTouchHitBar(pts[i].x, pts[i].y, g_menu_x, g_menu_y,
                          g_frame_w, g_frame_h)) menu_touch = 1;
  if (g_touch_allowed && !g_edit && menu_touch && !g_prev_menu_touch) {
    g_menu_open = !g_menu_open; g_pause_sync = 1; g_mask = 0;
  }
  g_prev_menu_touch = menu_touch;
  if (g_menu_open) { g_mask = 0; return; }

  /* EDIT / DONE (movible): toque corto alterna edición; en edición,
   * arrastrar la barra la mueve y soltar sin mover = DONE. */
  int edit_touch = 0;
  for (int i = 0; i < n; i++)
    if (BigRunTouchHitBar(pts[i].x, pts[i].y, g_edit_x, g_edit_y,
                          g_frame_w, g_frame_h)) edit_touch = 1;
  if (g_enabled && !g_edit && edit_touch && !g_prev_edit_touch) {
    g_edit = 1; g_drag = -1; g_drag_bar = -1;
  }
  g_prev_edit_touch = edit_touch;

  if (g_edit) {
    g_mask = 0;
    /* Barra de edición: RESET, -, +, O-, O+ con el hit EXACTO de lo
     * dibujado (antes zonas fijas que en frame ancho no coincidían). */
    static const struct { float cx; int act; } kEditBar[] = {
      {0.30f,0},{0.40f,1},{0.50f,2},{0.60f,3},{0.70f,4}};
    static int prev_bar;
    int bar = -1;
    for (int i = 0; i < n && bar < 0; i++)
      for (int k = 0; k < 5; k++)
        if (BigRunTouchHitBar(pts[i].x, pts[i].y, kEditBar[k].cx, 0.33f,
                              g_frame_w, g_frame_h)) { bar = kEditBar[k].act; break; }
    if (bar >= 0 && !prev_bar) {
      if (bar == 0) { memcpy(g_btn, g_default, sizeof g_btn);
                      g_menu_x = 0.5f; g_menu_y = 0.055f;
                      g_edit_x = 0.5f; g_edit_y = 0.17f; }
      else if (bar == 1) g_scale = fmaxf(0.6f, g_scale - 0.1f);
      else if (bar == 2) g_scale = fminf(1.8f, g_scale + 0.1f);
      else if (bar == 3) g_opacity = fmaxf(0.15f, g_opacity - 0.1f);
      else g_opacity = fminf(0.9f, g_opacity + 0.1f);
      save_config();
    }
    prev_bar = bar >= 0;
    /* Arrastrar: botones de juego y barras MENU/EDIT (layout completo). */
    if (g_drag >= 0 || g_drag_bar >= 0) {
      int alive = 0;
      for (int i = 0; i < n; i++)
        if (pts[i].id == g_drag_finger) {
          alive = 1;
          float nx = fminf(0.98f, fmaxf(0.02f, pts[i].x));
          float ny = fminf(0.98f, fmaxf(0.02f, pts[i].y));
          if (fabsf(nx - g_drag_start_x) > 0.01f ||
              fabsf(ny - g_drag_start_y) > 0.01f) g_drag_moved = 1;
          if (g_drag >= 0) { g_btn[g_drag].x = nx; g_btn[g_drag].y = ny; }
          else if (g_drag_bar == 0) { g_menu_x = nx; g_menu_y = ny; }
          else { g_edit_x = nx; g_edit_y = ny; }
        }
      if (!alive) {
        int was_edit_bar = g_drag_bar == 1, moved = g_drag_moved;
        g_drag = -1; g_drag_bar = -1; g_drag_moved = 0;
        save_config();
        /* Toque corto en EDIT/DONE sin arrastrar: salir de edición. */
        if (was_edit_bar && !moved) { g_edit = 0; save_config(); }
      }
    } else {
      for (int i = 0; i < n && g_drag < 0 && g_drag_bar < 0; i++) {
        if (BigRunTouchHitBar(pts[i].x, pts[i].y, g_menu_x, g_menu_y,
                              g_frame_w, g_frame_h)) {
          g_drag_bar = 0; g_drag_finger = pts[i].id;
          g_drag_start_x = pts[i].x; g_drag_start_y = pts[i].y; g_drag_moved = 0;
          break;
        }
        if (BigRunTouchHitBar(pts[i].x, pts[i].y, g_edit_x, g_edit_y,
                              g_frame_w, g_frame_h)) {
          g_drag_bar = 1; g_drag_finger = pts[i].id;
          g_drag_start_x = pts[i].x; g_drag_start_y = pts[i].y; g_drag_moved = 0;
          break;
        }
        for (int b = 0; b < NBTN; b++)
          if (hit(&g_btn[b], pts[i].x, pts[i].y, aspect)) {
            g_drag = b; g_drag_finger = pts[i].id;
            g_drag_start_x = pts[i].x; g_drag_start_y = pts[i].y; g_drag_moved = 0;
            break;
          }
      }
    }
    return;
  }

  if (!g_enabled) { g_mask = 0; return; }
  uint16_t mask = 0;
  for (int b = 0; b < NBTN; b++) {
    g_btn[b].pressed = 0;
    for (int i = 0; i < n; i++)
      if (hit(&g_btn[b], pts[i].x, pts[i].y, aspect)) {
        g_btn[b].pressed = 1;
        mask |= g_btn[b].bit;
        break;
      }
  }
  g_mask = mask;
}

bool BigRunTouchFrameBegin(uint32_t *inputs) {
  init_once();
  perf_log_frame_begin();
  /* Cursor: basta al adjuntar, con menú abierto y un recordatorio
   * cada 120 frames; llamarlo cada frame es trabajo del SO inútil. */
  if (g_menu_open || (g_frames_seen % 120) == 0) show_pc_cursor();
  if (g_frames_seen < 1000000) g_frames_seen++;
  /* Oferta de continuar: al arrancar la partida, si hay autoguardado
   * y la opcion esta activa, pausa con dialogo propio (continuar /
   * empezar de nuevo). BIGRUN_CONTINUE=auto|never para pruebas. */
  if (g_frames_seen == 2 && g_autosave_on && autosave_exists()) {
    const char *cont = getenv("BIGRUN_CONTINUE");
    if (cont && !strcmp(cont, "auto")) {
      if (autosave_load()) SDL_Log("BigRunRecomp autoguardado: continuado (auto)");
    } else if (!cont || strcmp(cont, "never") != 0) {
      g_continue_offer = 1; g_continue_item = 0;
      g_menu_open = 1; g_pause_sync = 1;
      SDL_Log("BigRunRecomp autoguardado: oferta de continuar");
    }
  }
  poll();
  if (inputs && g_enabled && !g_edit)
    *inputs |= BigRunTouchStripStateGesture(g_mask);
  return true;
}

/* ---- dibujo ---- */
/* Fuente 3x5 mínima para etiquetas y FPS. */
static const char *glyph(char c) {
  switch (c) {
    case '0': return "111101101101111"; case '1': return "010010010010010";
    case '2': return "111001111100111"; case '3': return "111001111001111";
    case '4': return "101101111001001"; case '5': return "111100111001111";
    case '6': return "111100111101111"; case '7': return "111001001010010";
    case '8': return "111101111101111"; case '9': return "111101111001111";
    case 'A': return "010101111101101"; case 'B': return "110101110101110";
    case 'D': return "110101101101110"; case 'E': return "111100110100111";
    case 'F': return "111100110100100"; case 'L': return "100100100100111";
    case 'O': return "010101101101010"; case 'P': return "110101110100100";
    case 'R': return "110101110101101"; case 'S': return "011100010001110";
    case 'T': return "111010010010010"; case 'X': return "101101010101101";
    case 'C': return "011100100100011"; case 'G': return "011100101101011";
    case 'H': return "101101111101101"; case 'I': return "111010010010111";
    case 'J': return "001001001101010"; case 'K': return "101101110101101";
    case 'M': return "101111111101101"; case 'N': return "101111111111101";
    case 'Q': return "010101101110011"; case 'U': return "101101101101111";
    case 'V': return "101101101101010"; case 'W': return "101101111111101";
    case 'Z': return "111001010100111"; case ':': return "000010000010000";
    case '/': return "001001010100100"; case '%': return "101001010100101";
    case '.': return "000000000000010"; case '(': return "001010010010001";
    case ')': return "100010001010100"; case '=': return "000111000111000";
    case 'Y': return "101101010010010"; case '^': return "010101000000000";
    case 'v': return "000000101010010"; case '<': return "001010100010001";
    case '>': return "100010001010100"; case '-': return "000000111000000";
    case '+': return "000010111010000"; case ' ': return "000000000000000";
    default:  return "000000000000000";
  }
}
static void blend_px(uint8_t *dst, size_t pitch, int w, int h,
                     int x, int y, uint32_t rgb, float alpha) {
  if (x < 0 || y < 0 || x >= w || y >= h) return;
  uint32_t *px = (uint32_t *)(dst + (size_t)y * pitch) + x;
  uint32_t cur = *px;
  int a = (int)(alpha * 256.0f), ia = 256 - a;
  int r = (int)(((rgb >> 16) & 0xff) * a + ((cur >> 16) & 0xff) * ia) >> 8;
  int g = (int)(((rgb >> 8) & 0xff) * a + ((cur >> 8) & 0xff) * ia) >> 8;
  int b = (int)((rgb & 0xff) * a + (cur & 0xff) * ia) >> 8;
  *px = 0xff000000u | (uint32_t)(r << 16) | (uint32_t)(g << 8) | (uint32_t)b;
}
/* El frame ancho se presenta con PAR 7/6 (pixeles SNES): el juego se
 * ve fiel, pero el texto/panel del menu, disenado en pixeles
 * cuadrados, se estiraba un 17% en horizontal. Al dibujar el menu se
 * comprime x por 6/7 alrededor del centro; menu_click deshace la
 * misma transformada, asi dibujo e hit rects coinciden. */
static float g_menu_xscale = 1.0f;
static int g_menu_cx;
static int menu_x(int x) {
  return g_menu_cx + (int)((x - g_menu_cx) * g_menu_xscale + 0.5f);
}
static void draw_text(uint8_t *dst, size_t pitch, int w, int h,
                      int cx, int cy, const char *s, int scale, uint32_t rgb) {
  int tw = (int)strlen(s) * 4 * scale - scale;
  int x0 = cx - tw / 2, y0 = cy - (5 * scale) / 2;
  for (int i = 0; s[i]; i++) {
    char ch = s[i]; if (ch >= 'a' && ch <= 'z') ch -= 32;
    const char *gl = glyph(ch);
    for (int gy = 0; gy < 5; gy++)
      for (int gx = 0; gx < 3; gx++)
        if (gl[gy * 3 + gx] == '1')
          for (int dy = 0; dy < scale; dy++)
            for (int dx = 0; dx < scale; dx++)
              blend_px(dst, pitch, w, h,
                       menu_x(x0 + i * 4 * scale + gx * scale + dx),
                       y0 + gy * scale + dy, rgb, 0.95f);
  }
}
/* Blend rápido por frame (Android): alfa y componentes fuente se
 * precalculan una vez por forma, sin bounds-check ni float por píxel.
 * Mismo resultado entero que blend_px; medido ~1,75x en el círculo. */
static inline uint32_t blend_fast(uint32_t cur, int sr, int sg, int sb,
                                  int ia) {
  return 0xff000000u |
         ((uint32_t)((sr + (int)((cur >> 16) & 0xff) * ia) >> 8) << 16) |
         ((uint32_t)((sg + (int)((cur >> 8) & 0xff) * ia) >> 8) << 8) |
         (uint32_t)((sb + (int)(cur & 0xff) * ia) >> 8);
}
static int isqrt_i(int v) {
  int s = (int)sqrtf((float)v);
  while ((s + 1) * (s + 1) <= v) s++;
  while (s * s > v) s--;
  return s;
}
static void blend_rect(uint8_t *dst, size_t pitch, int w, int h,
                       int x0, int y0, int x1, int y1,
                       uint32_t rgb, float alpha) {
  if (x0 < 0) x0 = 0;
  if (y0 < 0) y0 = 0;
  if (x1 >= w) x1 = w - 1;
  if (y1 >= h) y1 = h - 1;
  int a = (int)(alpha * 256.0f), ia = 256 - a;
  int sr = (int)((rgb >> 16) & 0xff) * a;
  int sg = (int)((rgb >> 8) & 0xff) * a;
  int sb = (int)(rgb & 0xff) * a;
  for (int y = y0; y <= y1; y++) {
    uint32_t *row = (uint32_t *)(dst + (size_t)y * pitch);
    for (int x = x0; x <= x1; x++) row[x] = blend_fast(row[x], sr, sg, sb, ia);
  }
}
static void draw_button(uint8_t *dst, size_t pitch, int w, int h,
                        const TouchButton *b) {
  int cx = (int)(b->x * w), cy = (int)(b->y * h);
  int r = (int)(b->r * g_scale * h);
  uint32_t fill = b->pressed ? 0x33cc66 : 0x222831;
  float alpha = b->pressed ? fminf(0.9f, g_opacity + 0.3f) : g_opacity;
  int a = (int)(alpha * 256.0f), ia = 256 - a;
  int fr = (int)((fill >> 16) & 0xff) * a;
  int fg = (int)((fill >> 8) & 0xff) * a;
  int fb = (int)(fill & 0xff) * a;
  int wr = 255 * a;
  int r2 = r * r, ring = (r - 2) * (r - 2);
  for (int dy = -r; dy <= r; dy++) {
    int y = cy + dy;
    if (y < 0 || y >= h) continue;
    int dxm = isqrt_i(r2 - dy * dy);
    int x0 = cx - dxm, x1 = cx + dxm;
    if (x0 < 0) x0 = 0;
    if (x1 >= w) x1 = w - 1;
    int dxr = dy * dy < ring ? isqrt_i(ring - dy * dy) : -1;
    uint32_t *row = (uint32_t *)(dst + (size_t)y * pitch);
    for (int x = x0; x <= x1; x++) {
      int dx = x - cx;
      row[x] = (dx > dxr || dx < -dxr)
                   ? blend_fast(row[x], wr, wr, wr, ia)
                   : blend_fast(row[x], fr, fg, fb, ia);
    }
  }
  draw_text(dst, pitch, w, h, cx, cy, b->label, r >= 22 ? 3 : (r >= 14 ? 2 : 1), 0xffffff);
}
static void draw_bar(uint8_t *dst, size_t pitch, int w, int h,
                     float cx, float cy, const char *label) {
  int hw = (int)(0.085f * h);
  int x0 = (int)(cx * w) - hw, x1 = (int)(cx * w) + hw;
  int y0 = (int)((cy - 0.04f) * h), y1 = (int)((cy + 0.04f) * h);
  blend_rect(dst, pitch, w, h, x0, y0, x1, y1, 0x222831, 0.75f);
  draw_text(dst, pitch, w, h, (x0 + x1) / 2, (y0 + y1) / 2, label, 1, 0xffffff);
}

static void draw_menu(uint8_t *dst, size_t pitch, int w, int h);
int BigRunTouchDrawFrame(uint8_t *dst, size_t pitch, const uint8_t *field,
                         int frame_w, int frame_h, double alpha) {
  (void)alpha;
  init_once();
  uint64_t draw_start_ns = g_perf_log ? SDL_GetTicksNS() : 0;
  if (!dst || !field || frame_w <= 0 || frame_h <= 0) return 0;
  /* Siempre componer: MENU debe verse aunque el tactil este apagado,
   * para poder reactivarlo desde el menu de pausa. */
  g_frame_w = frame_w; g_frame_h = frame_h;
  /* Fondo de bandas + juego 256x224 centrado, fiel 4:3. */
  int gx = game_x();
  /* Bandas: plantilla de fila precalculada, memcpy en vez de bucle. */
  static uint32_t band_row[640];
  static int band_row_w;
  if (band_row_w != frame_w) {
    for (int x = 0; x < frame_w && x < 640; x++) band_row[x] = 0xff0b0e14u;
    band_row_w = frame_w;
  }
  for (int y = 0; y < frame_h; y++) {
    uint32_t *row = (uint32_t *)(dst + (size_t)y * pitch);
    if (gx > 0) memcpy(row, band_row, (size_t)gx * 4);
    int copy = frame_w - gx < 256 ? frame_w - gx : 256;
    if (copy > 0)
      memcpy(row + gx, field + (size_t)y * 256 * 4, (size_t)copy * 4);
    if (gx + copy < frame_w)
      memcpy(row + gx + copy, band_row,
             (size_t)(frame_w - gx - copy) * 4);
  }

  /* MENU/EDIT son del overlay tactil: solo Android (o BIGRUN_TOUCH=1).
   * En PC el menu de pausa se abre con ESC, sin barras en pantalla. */
  if (g_touch_allowed)
    draw_bar(dst, pitch, frame_w, frame_h, g_menu_x, g_menu_y, "MENU");
  if (g_enabled && !g_menu_open) {
    for (int i = 0; i < NBTN; i++)
      draw_button(dst, pitch, frame_w, frame_h, &g_btn[i]);
    draw_bar(dst, pitch, frame_w, frame_h, g_edit_x, g_edit_y, g_edit ? "DONE" : "EDIT");
    if (g_edit) {
      draw_bar(dst, pitch, frame_w, frame_h, 0.30f, 0.33f, "RESET");
      draw_bar(dst, pitch, frame_w, frame_h, 0.40f, 0.33f, "-");
      draw_bar(dst, pitch, frame_w, frame_h, 0.50f, 0.33f, "+");
      draw_bar(dst, pitch, frame_w, frame_h, 0.60f, 0.33f, "O-");
      draw_bar(dst, pitch, frame_w, frame_h, 0.70f, 0.33f, "O+");
    }
  }
  if (g_fps_on) {
    uint64_t now = SDL_GetTicks();
    g_fps_frames++;
    if (g_fps_last_ms == 0) g_fps_last_ms = now;
    if (now - g_fps_last_ms >= 500) {
      g_fps_value = (int)(g_fps_frames * 1000u / (now - g_fps_last_ms));
      g_fps_frames = 0; g_fps_last_ms = now;
    }
    char buf[16];
    snprintf(buf, sizeof buf, "%d FPS", g_fps_value);
    int tw = (int)strlen(buf) * 4 + 4;
    blend_rect(dst, pitch, frame_w, frame_h, 0, 0, tw - 1, 8,
               0x000000, 0.55f);
    draw_text(dst, pitch, frame_w, frame_h, tw / 2, 4, buf, 1, 0x7dff7d);
  }
  if (g_menu_open) draw_menu(dst, pitch, frame_w, frame_h);
  if (draw_start_ns) {
    uint64_t draw_ns = SDL_GetTicksNS() - draw_start_ns;
    g_perf_draw_sum_ns += draw_ns;
    if (draw_ns > g_perf_draw_max_ns) g_perf_draw_max_ns = draw_ns;
    g_perf_draws++;
  }
  return 1;
}


/* Pseudo-hi-res: en las lineas marcadas, cada columna logica lleva
 * dos puntos fisicos, sub (par) y main (impar); el juego los usa
 * como transparencia (noche/faros, mapa). Se promedian main+sub por
 * columna -- el efecto semitransparente buscado, sin barras
 * verticales -- y el campo resultante pasa por la composicion
 * normal (overlay/menu/FPS); despues se duplica cada pixel a la
 * superficie fisica 2x que espera el presentador. */
int BigRunTouchDrawHiresFrame(uint8_t *dst, size_t pitch,
                              const SnesHiresField *field,
                              int frame_w, int frame_h, double alpha) {
  if (!dst || !field || !field->main_pixels || frame_w <= 0 ||
      frame_h <= 0 || frame_w > 640 || frame_h > 240 ||
      pitch < (size_t)frame_w * 8)
    return 0;
  static uint32_t blended[256 * 240];
  static uint32_t composed[640 * 240];
  int fw = field->width < 256 ? field->width : 256;
  int fh = field->height < frame_h ? field->height : frame_h;
  for (int y = 0; y < fh; y++) {
    const uint32_t *main_row =
        (const uint32_t *)(field->main_pixels + (size_t)y * field->main_pitch);
    const uint32_t *sub_row = main_row;
    if (field->sub_pixels && field->lines && field->lines[(y + 1) % 240])
      sub_row =
          (const uint32_t *)(field->sub_pixels + (size_t)y * field->sub_pitch);
    for (int x = 0; x < fw; x++) {
      uint32_t a = main_row[x], b = sub_row[x];
      blended[y * 256 + x] =
          0xff000000u | (((a & 0x00fefefeu) >> 1) +
                         ((b & 0x00fefefeu) >> 1) + (a & b & 0x00010101u));
    }
  }
  if (!BigRunTouchDrawFrame((uint8_t *)composed, (size_t)frame_w * 4,
                            (const uint8_t *)blended, frame_w, frame_h,
                            alpha))
    return 0;
  for (int y = 0; y < frame_h; y++) {
    uint32_t *row = (uint32_t *)(dst + (size_t)y * pitch);
    for (int x = 0; x < frame_w; x++)
      row[x * 2] = row[x * 2 + 1] = composed[y * frame_w + x];
  }
  return 1;
}

/* ================= Menú de pausa por secciones =================
 * ESC (escritorio), botón MENU del overlay o tecla atrás/menú de Android.
 * Pausa real: poll_pause sincroniza g_paused del host con el menú.
 * Acciones del host (save states F11, launcher Ctrl+L, volumen, pantalla
 * completa, escala de ventana) se invocan con eventos SDL sintéticos con
 * los atajos por defecto del framework; si el jugador remapeó esos
 * atajos en config.ini, esas filas usan su remapeo o no actúan. */
typedef struct { const char *label; int action; } MenuItem;
enum {
  ACT_NONE, ACT_RESUME, ACT_SAVESTATES, ACT_LAUNCHER, ACT_QUIT,
  ACT_EDIT_TOUCH, ACT_TOUCH_TOGGLE, ACT_SIZE_DOWN, ACT_SIZE_UP,
  ACT_OP_DOWN, ACT_OP_UP, ACT_TOUCH_RESET,
  ACT_FULLSCREEN, ACT_WIN_UP, ACT_WIN_DOWN,
  ACT_VOL_UP, ACT_VOL_DOWN, ACT_FPS_TOGGLE, ACT_SAVE_CONFIG,
  ACT_AUTOSAVE_TOGGLE, ACT_AUTOSAVE_CONTINUE, ACT_AUTOSAVE_DELETE,
  ACT_EXPORT_PERF_LOG
};
static const MenuItem kItemsJuego[] = {
  {"CONTINUAR", ACT_RESUME}, {"GUARDADO / ESTADOS", ACT_SAVESTATES},
  {"LAUNCHER COMPLETO", ACT_LAUNCHER}, {"SALIR DEL JUEGO", ACT_QUIT}};
static const MenuItem kItemsControles[] = {
  {"EDITAR LAYOUT COMPLETO", ACT_EDIT_TOUCH},
  {"TACTIL SI/NO", ACT_TOUCH_TOGGLE},
  {"TAMANO -", ACT_SIZE_DOWN}, {"TAMANO +", ACT_SIZE_UP},
  {"OPACIDAD -", ACT_OP_DOWN}, {"OPACIDAD +", ACT_OP_UP},
  {"RESTABLECER TACTIL", ACT_TOUCH_RESET},
  {"REMAPEO TECLADO/MANDO", ACT_LAUNCHER}};
static const MenuItem kItemsPantalla[] = {
  {"PANTALLA COMPLETA", ACT_FULLSCREEN},
  {"VENTANA +", ACT_WIN_UP}, {"VENTANA -", ACT_WIN_DOWN},
  {"MONITOR FPS SI/NO", ACT_FPS_TOGGLE}};
static const MenuItem kItemsAudio[] = {
  {"VOLUMEN +", ACT_VOL_UP}, {"VOLUMEN -", ACT_VOL_DOWN},
  {"AJUSTES DE AUDIO", ACT_LAUNCHER}};
/* Sin filas informativas que no hacen nada (decisión de Ivan 2026-12-22):
 * el aviso «sin SRAM» y el atajo F10 viven en la documentación. */
static const MenuItem kItemsGuardado[] = {
  {"ESTADOS: GUARDAR/CARGAR", ACT_SAVESTATES},
  {"AUTOGUARDADO AL SALIR", ACT_AUTOSAVE_TOGGLE},
  {"CONTINUAR AUTOGUARDADO", ACT_AUTOSAVE_CONTINUE},
  {"BORRAR AUTOGUARDADO", ACT_AUTOSAVE_DELETE},
  {"GUARDAR CONFIGURACION", ACT_SAVE_CONFIG}};
static const MenuItem kItemsFps[] = {
  {"MONITOR FPS SI/NO", ACT_FPS_TOGGLE},
  {"EXPORTAR LOG RENDIMIENTO", ACT_EXPORT_PERF_LOG}};
typedef struct { const char *name; const MenuItem *items; int count; } MenuSection;
static const MenuSection kSections[] = {
  {"JUEGO", kItemsJuego, (int)(sizeof kItemsJuego / sizeof kItemsJuego[0])},
  {"CONTROLES", kItemsControles, (int)(sizeof kItemsControles / sizeof kItemsControles[0])},
  {"PANTALLA", kItemsPantalla, (int)(sizeof kItemsPantalla / sizeof kItemsPantalla[0])},
  {"AUDIO", kItemsAudio, (int)(sizeof kItemsAudio / sizeof kItemsAudio[0])},
  {"GUARDADO", kItemsGuardado, (int)(sizeof kItemsGuardado / sizeof kItemsGuardado[0])},
  {"FPS", kItemsFps, (int)(sizeof kItemsFps / sizeof kItemsFps[0])}};
#define NSECTIONS (int)(sizeof(kSections) / sizeof(kSections[0]))
/* En PC sin overlay, Controles no muestra filas tactiles que no
 * aplican: solo el remapeo teclado/mando. */
static const MenuItem kItemsControlesPC[] = {
  {"REMAPEO TECLADO/MANDO", ACT_LAUNCHER}};
static const MenuItem *section_items(int sec_idx, int *count) {
  if (sec_idx == 1 && !g_touch_allowed) {
    *count = (int)(sizeof kItemsControlesPC / sizeof kItemsControlesPC[0]);
    return kItemsControlesPC;
  }
  *count = kSections[sec_idx].count;
  return kSections[sec_idx].items;
}

static void menu_close(void) {
  g_menu_open = 0; g_states_open = 0; g_confirm_open = 0;
  g_continue_offer = 0; g_pause_sync = 1; g_mask = 0;
  for (int i = 0; i < NBTN; i++) g_btn[i].pressed = 0;
  /* El dedo que cerro/cargo no debe reabrir ni pulsar botones al
   * volver al juego: MENU exige soltar y volver a tocar, y el mask
   * se recalcula desde cero en el siguiente poll sin menu. */
  g_prev_menu_touch = 1;
  g_ignore_count = 0;
  for (int i = 0; i < g_event_finger_count && g_ignore_count < 16; i++)
    g_ignore_ids[g_ignore_count++] = g_event_fingers[i].id;
  if (SDL_GetMouseState(NULL, NULL) & SDL_BUTTON_LMASK)
    if (g_ignore_count < 16) g_ignore_ids[g_ignore_count++] = UINT64_MAX;
}
static int slot_exists(int slot) {
  char path[512]; RtlSaveSlotPath(slot, path, sizeof path);
  if (!path[0]) return 0;
  FILE *f = fopen(path, "rb");
  if (!f) return 0;
  fclose(f); return 1;
}
/* Autoguardado: archivo PROPIO (autosave.sav) en la misma carpeta de
 * saves que los slots, derivado de la ruta del slot 0. Nunca toca los
 * slots manuales 1-4 ni el quick del host. */
static int autosave_path(char *buf, size_t cap) {
  char slot0[512]; RtlSaveSlotPath(0, slot0, sizeof slot0);
  if (!slot0[0]) return 0;
  char *slash = strrchr(slot0, '/');
  char *bslash = strrchr(slot0, '\\');
  if (bslash > slash) slash = bslash;
  if (slash) *slash = 0;
  int n = slash ? snprintf(buf, cap, "%s/autosave.sav", slot0)
                : snprintf(buf, cap, "autosave.sav");
  return n > 0 && (size_t)n < cap;
}
static int autosave_exists(void) {
  char path[512];
  if (!autosave_path(path, sizeof path)) return 0;
  FILE *f = fopen(path, "rb");
  if (!f) return 0;
  fclose(f); return 1;
}
static int autosave_save(const char *why) {
  if (!BigRunAutosaveShouldSave(g_autosave_on, g_frames_seen,
                                 g_continue_offer)) {
    SDL_Log("BigRunRecomp autoguardado: omitido (%s, on=%d frames=%d oferta=%d)",
            why, g_autosave_on, g_frames_seen, g_continue_offer);
    return 0;
  }
  char path[512];
  if (!autosave_path(path, sizeof path)) return 0;
  RtlEnsureSaveDir();
  int ok = RtlSaveSnapshot(path) ? 1 : 0;
  SDL_Log("BigRunRecomp autoguardado (%s): %s -> %s",
          why, ok ? "GUARDADO" : "ERROR", path);
  return ok;
}
static int autosave_load(void) {
  char path[512];
  if (!autosave_path(path, sizeof path) || !autosave_exists()) return 0;
  int ok = RtlLoadSnapshot(path) ? 1 : 0;
  if (ok) RtlAudioResetDelivery();
  SDL_Log("BigRunRecomp autoguardado: cargar -> %s", ok ? "OK" : "ERROR");
  return ok;
}
static bool SDLCALL BigRunLifecycleWatch(void *userdata, SDL_Event *event) {
  (void)userdata;
  if (!event) return true;
  if (event->type == SDL_EVENT_TERMINATING)
    autosave_save("terminating");
  else if (event->type == SDL_EVENT_WILL_ENTER_BACKGROUND)
    autosave_save("segundo plano (watch)");
  return true;
}
static void do_save_slot(int slot) {
  int ok = snes_savestate_menu_write_slot(slot);
  snprintf(g_states_status, sizeof g_states_status,
           ok && slot_exists(slot) ? "GUARDADO EN SLOT %d" : "ERROR AL GUARDAR %d",
           slot + 1);
  SDL_Log("BigRunRecomp estados: guardar slot %d -> %s", slot + 1, g_states_status);
}
static void do_load_slot(int slot) {
  RtlSaveLoad(2, slot);
  RtlAudioResetDelivery();
  SDL_Log("BigRunRecomp estados: cargado slot %d", slot + 1);
  menu_close();  /* cargar y seguir jugando */
}
/* Confirmacion: item 0 = si, 1 = cancelar (defecto). Cancelar deja
 * todo como estaba y vuelve al submenu de estados. */
static void BigRunConfirmActivate(int item) {
  if (!g_confirm_open) return;
  int kind = g_confirm_kind, slot = g_confirm_slot;
  g_confirm_open = 0;
  if (item != 0) {
    snprintf(g_states_status, sizeof g_states_status, "CANCELADO");
    SDL_Log("BigRunRecomp estados: confirmacion cancelada (slot %d)", slot + 1);
    return;
  }
  if (kind == 1) do_save_slot(slot);
  else do_load_slot(slot);
}
static void states_activate(int row) {
  int act = BigRunStatesRowAction(row);
  if (act < 0 || g_confirm_open) return;
  g_states_item = row;
  if (act == 8) { g_states_open = 0; g_states_status[0] = 0; return; }
  if (act < 4) {
    if (BigRunConfirmNeeded(0, slot_exists(act))) {
      g_confirm_open = 1; g_confirm_kind = 1; g_confirm_slot = act;
      g_confirm_item = BIGRUN_CONFIRM_DEFAULT;
      g_states_status[0] = 0;
      return;
    }
    do_save_slot(act);
    return;  /* quedarse: se puede guardar otro o VOLVER */
  }
  int slot = act - 4;
  if (!slot_exists(slot)) {
    snprintf(g_states_status, sizeof g_states_status, "SLOT %d VACIO", slot + 1);
    return;
  }
  if (BigRunConfirmNeeded(1, 1)) {
    g_confirm_open = 1; g_confirm_kind = 2; g_confirm_slot = slot;
    g_confirm_item = BIGRUN_CONFIRM_DEFAULT;
    g_states_status[0] = 0;
    return;
  }
  do_load_slot(slot);
}
static int g_synthetic_keys; /* eventos propios: no consumirlos en el menú */
static void push_key(SDL_Keycode key, SDL_Keymod mod) {
  g_synthetic_keys += 2;
  for (int down = 1; down >= 0; down--) {
    SDL_Event e; SDL_zero(e);
    e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    e.key.key = key; e.key.mod = mod;
    e.key.scancode = SDL_GetScancodeFromKey(key, NULL);
    e.key.down = down != 0;
    SDL_PushEvent(&e);
  }
}
static void menu_action(int action) {
  init_once();
  switch (action) {
    case ACT_RESUME: menu_close(); break;
    case ACT_SAVESTATES: g_states_open = 1; g_states_item = 0;
                         g_menu_section = 4; /* GUARDADO */
                         g_states_status[0] = 0; break;
    case ACT_LAUNCHER: menu_close(); push_key(SDLK_L, SDL_KMOD_CTRL); break;
    case ACT_QUIT: autosave_save("salir del menu");
                   { SDL_Event e; SDL_zero(e); e.type = SDL_EVENT_QUIT;
                     SDL_PushEvent(&e); } break;
    case ACT_EDIT_TOUCH: if (!g_touch_allowed) break;
      menu_close(); g_enabled = 1; g_edit = 1; break;
    case ACT_TOUCH_TOGGLE: if (!g_touch_allowed) break;
      g_enabled = !g_enabled; save_config(); break;
    case ACT_SIZE_DOWN: g_scale = fmaxf(0.6f, g_scale - 0.1f); save_config(); break;
    case ACT_SIZE_UP: g_scale = fminf(1.8f, g_scale + 0.1f); save_config(); break;
    case ACT_OP_DOWN: g_opacity = fmaxf(0.15f, g_opacity - 0.1f); save_config(); break;
    case ACT_OP_UP: g_opacity = fminf(0.9f, g_opacity + 0.1f); save_config(); break;
    case ACT_TOUCH_RESET: memcpy(g_btn, g_default, sizeof g_btn);
                          g_menu_x = 0.5f; g_menu_y = 0.055f;
                          g_edit_x = 0.5f; g_edit_y = 0.17f;
                          g_scale = 1.0f; g_opacity = 0.45f; save_config(); break;
    case ACT_FULLSCREEN:
      /* Toggle propio en ambos sentidos (antes Alt+Enter sintetico:
       * entraba y ya no volvia). Estado solicitado persistido y
       * aplicado a SDL + immersive Java; la fila muestra SI/NO. */
      g_fullscreen_on = BigRunFullscreenToggle(g_fullscreen_on);
      save_config(); apply_fullscreen(); break;
    case ACT_WIN_UP: push_key(SDLK_UP, SDL_KMOD_CTRL); break;
    case ACT_WIN_DOWN: push_key(SDLK_DOWN, SDL_KMOD_CTRL); break;
    case ACT_VOL_UP: push_key(SDLK_KP_PLUS, 0); break;
    case ACT_VOL_DOWN: push_key(SDLK_KP_MINUS, 0); break;
    case ACT_FPS_TOGGLE: g_fps_on = !g_fps_on; save_config(); break;
    case ACT_EXPORT_PERF_LOG: {
#ifdef __ANDROID__
      extern int BigRunAndroidExportPerfLog(const char *src_path);
      char *pref = SDL_GetPrefPath("BigRunRecomp", "BigRun");
      char src[1024];
      snprintf(src, sizeof src, "%sbigrun-perf.log", pref ? pref : "");
      if (pref) SDL_free(pref);
      snprintf(g_menu_status, sizeof g_menu_status, "%s",
               BigRunAndroidExportPerfLog(src)
                   ? "LOG EN DESCARGAS: BIGRUN-PERF.LOG"
                   : "NO SE PUDO EXPORTAR EL LOG");
#else
      snprintf(g_menu_status, sizeof g_menu_status,
               "LOG: BIGRUN-PERF.LOG JUNTO AL JUEGO");
#endif
      break; }
    case ACT_SAVE_CONFIG: save_config();
      snprintf(g_menu_status, sizeof g_menu_status, "CONFIGURACION GUARDADA");
      break;
    case ACT_AUTOSAVE_TOGGLE:
      g_autosave_on = !g_autosave_on; save_config();
      snprintf(g_menu_status, sizeof g_menu_status,
               g_autosave_on ? "AUTOGUARDADO ACTIVADO: GUARDA AL SALIR"
                             : "AUTOGUARDADO DESACTIVADO");
      break;
    case ACT_AUTOSAVE_CONTINUE:
      if (autosave_load()) menu_close();
      else snprintf(g_menu_status, sizeof g_menu_status,
                    "NO HAY AUTOGUARDADO");
      break;
    case ACT_AUTOSAVE_DELETE: {
      char path[512];
      if (autosave_path(path, sizeof path) && autosave_exists() &&
          remove(path) == 0)
        snprintf(g_menu_status, sizeof g_menu_status, "AUTOGUARDADO BORRADO");
      else
        snprintf(g_menu_status, sizeof g_menu_status, "NO HAY AUTOGUARDADO");
      break; }
    default: break;
  }
}
static void menu_activate(void) {
  int sec_count; const MenuItem *sec_items =
      section_items(g_menu_section, &sec_count);
  if (g_menu_item >= 0 && g_menu_item < sec_count)
    menu_action(sec_items[g_menu_item].action);
}
/* Geometría compartida dibujo/clics (coords 256x224). */
#define MENU_SEC_X0 14
#define MENU_SEC_X1 84
#define MENU_ITEM_X0 92
#define MENU_ITEM_X1 242
#define MENU_ROW_Y 46
#define MENU_ROW_H 15
static int menu_click(float nx, float ny) {
  int x = (int)(nx * g_frame_w) - game_x(), y = (int)(ny * 224);
  /* Deshace la compresion 6/7 del dibujo en frame ancho (PAR 7/6):
   * el clic cae sobre la fila tal como se ve, sin desfase. */
  if (g_frame_w > 256) x = 128 + (int)((x - 128) * 7.0f / 6.0f + 0.5f);
  if (g_confirm_open || g_continue_offer) {
    int row = BigRunConfirmRowAt(y);
    if (x >= 58 && x < 198 && row >= 0) {
      if (g_confirm_open) BigRunConfirmActivate(row);
      else if (row == 0) { if (autosave_load()) menu_close();
                           else { g_continue_offer = 0; menu_close(); } }
      else menu_close();  /* empezar de nuevo */
    }
    return 1;  /* el dialogo manda; fuera de filas no hace nada */
  }
  if (g_states_open) {
    int srow = BigRunMenuRowAt(y, 9);
    if (x >= MENU_SEC_X0 && x < MENU_SEC_X1) {
      int row = BigRunMenuRowAt(y, NSECTIONS);
      if (row >= 0) { g_states_open = 0; g_menu_section = row; g_menu_item = 0; }
      return 1;
    }
    if (x >= MENU_ITEM_X0 && x < MENU_ITEM_X1 && srow >= 0)
      states_activate(srow);
    return 1;
  }
  int sec_count; section_items(g_menu_section, &sec_count);
  int row = BigRunMenuRowAt(y, NSECTIONS > sec_count ? NSECTIONS : sec_count);
  if (row < 0) return 1;
  if (x >= MENU_SEC_X0 && x < MENU_SEC_X1 && row < NSECTIONS) {
    g_menu_section = row; g_menu_item = 0; return 1;
  }
  if (x >= MENU_ITEM_X0 && x < MENU_ITEM_X1 &&
      row < sec_count) {
    g_menu_item = row; menu_activate(); return 1;
  }
  return 1;
}

int BigRunMenuPollPause(int paused) {
  init_once();
  show_pc_cursor();
  /* En pausa el host no llama frame_begin: sin esto poll() no corre y
   * el toque en la barra MENU no cerraba el menu (solo las filas por
   * evento). poll_pause si se llama cada vuelta del bucle pausado. */
  if (g_menu_open) poll();
  if (!g_pause_sync) return 0;
  if (g_menu_open != (paused != 0)) return 1;  /* host alterna su pausa */
  g_pause_sync = 0;
  return 0;
}

int BigRunMenuHandleEvent(const SDL_Event *event) {
  if (!event) return 0;
  init_once();
  /* Las teclas sintéticas de las acciones del host (pantalla completa,
   * ventana, volumen) deben llegar al host: antes el propio menú las
   * consumía y esos botones no hacían nada. */
  if ((event->type == SDL_EVENT_KEY_DOWN ||
       event->type == SDL_EVENT_KEY_UP) && g_synthetic_keys > 0) {
    g_synthetic_keys--;
    return 0;
  }
  /* Cierre limpio y ciclo de vida Android: autoguardar antes de que
   * el host cierre o la app pase a segundo plano (si el sistema la
   * mata despues, el autoguardado ya esta en disco). No se consume el
   * evento: el host sigue su cierre/pausa normal. */
  if (event->type == SDL_EVENT_QUIT ||
      event->type == SDL_EVENT_WINDOW_CLOSE_REQUESTED ||
      event->type == SDL_EVENT_TERMINATING)
    autosave_save("cierre");
  else if (event->type == SDL_EVENT_WILL_ENTER_BACKGROUND ||
           event->type == SDL_EVENT_DID_ENTER_BACKGROUND)
    autosave_save("segundo plano");
  if (event->type == SDL_EVENT_KEY_DOWN && !event->key.repeat) {
    SDL_Keycode key = event->key.key;
    if (key == SDLK_ESCAPE || key == SDLK_AC_BACK || key == SDLK_MENU) {
      if (g_menu_open && g_confirm_open) BigRunConfirmActivate(1);
      else if (g_menu_open && g_continue_offer) menu_close();
      else if (g_menu_open && g_states_open) g_states_open = 0;  /* volver */
      else if (g_menu_open) menu_close();
      else { g_menu_open = 1; g_pause_sync = 1; }
      return 1;
    }
    if (!g_menu_open) return 0;
    if (g_confirm_open || g_continue_offer) {
      int *item = g_confirm_open ? &g_confirm_item : &g_continue_item;
      switch (key) {
        case SDLK_UP: case SDLK_DOWN: case SDLK_LEFT: case SDLK_RIGHT:
          *item = *item ? 0 : 1; break;
        case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE:
          if (g_confirm_open) BigRunConfirmActivate(*item);
          else if (*item == 0) { if (autosave_load()) menu_close();
                                 else menu_close(); }
          else menu_close();
          break;
        default: break;
      }
      return 1;
    }
    if (g_states_open) {
      switch (key) {
        case SDLK_UP: g_states_item = (g_states_item + 8) % 9; break;
        case SDLK_DOWN: g_states_item = (g_states_item + 1) % 9; break;
        case SDLK_LEFT: g_states_open = 0; break;
        case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE:
          states_activate(g_states_item); break;
        default: break;
      }
      return 1;
    }
    int sec_count; section_items(g_menu_section, &sec_count);
    switch (key) {
      case SDLK_UP: g_menu_item = (g_menu_item + sec_count - 1) % sec_count; break;
      case SDLK_DOWN: g_menu_item = (g_menu_item + 1) % sec_count; break;
      case SDLK_LEFT: g_menu_section = (g_menu_section + NSECTIONS - 1) % NSECTIONS;
                      g_menu_item = 0; break;
      case SDLK_RIGHT: case SDLK_TAB:
        g_menu_section = (g_menu_section + 1) % NSECTIONS; g_menu_item = 0; break;
      case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE: menu_activate(); break;
      default: break;
    }
    return 1;  /* el menú consume el teclado mientras está abierto */
  }
  if (g_menu_open && event->type == SDL_EVENT_KEY_UP) return 1;
  if (event->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
    int b = event->gbutton.button;
    if (b == SDL_GAMEPAD_BUTTON_GUIDE) {
      if (g_menu_open && g_confirm_open) BigRunConfirmActivate(1);
      else if (g_menu_open) menu_close();
      else { g_menu_open = 1; g_pause_sync = 1; }
      return 1;
    }
    if (!g_menu_open) return 0;
    if (g_confirm_open || g_continue_offer) {
      int *item = g_confirm_open ? &g_confirm_item : &g_continue_item;
      if (b == SDL_GAMEPAD_BUTTON_DPAD_UP || b == SDL_GAMEPAD_BUTTON_DPAD_DOWN ||
          b == SDL_GAMEPAD_BUTTON_DPAD_LEFT || b == SDL_GAMEPAD_BUTTON_DPAD_RIGHT)
        *item = *item ? 0 : 1;
      else if (b == SDL_GAMEPAD_BUTTON_SOUTH) {
        if (g_confirm_open) BigRunConfirmActivate(*item);
        else if (*item == 0) { autosave_load(); menu_close(); }
        else menu_close();
      } else if (b == SDL_GAMEPAD_BUTTON_EAST) {
        if (g_confirm_open) BigRunConfirmActivate(1);
        else menu_close();
      }
      return 1;
    }
    if (g_states_open) {
      if (b == SDL_GAMEPAD_BUTTON_DPAD_UP) g_states_item = (g_states_item + 8) % 9;
      else if (b == SDL_GAMEPAD_BUTTON_DPAD_DOWN) g_states_item = (g_states_item + 1) % 9;
      else if (b == SDL_GAMEPAD_BUTTON_SOUTH) states_activate(g_states_item);
      else if (b == SDL_GAMEPAD_BUTTON_EAST) g_states_open = 0;
      return 1;
    }
    int sec_count; section_items(g_menu_section, &sec_count);
    if (b == SDL_GAMEPAD_BUTTON_DPAD_UP)
      g_menu_item = (g_menu_item + sec_count - 1) % sec_count;
    else if (b == SDL_GAMEPAD_BUTTON_DPAD_DOWN)
      g_menu_item = (g_menu_item + 1) % sec_count;
    else if (b == SDL_GAMEPAD_BUTTON_DPAD_LEFT) {
      g_menu_section = (g_menu_section + NSECTIONS - 1) % NSECTIONS; g_menu_item = 0;
    } else if (b == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) {
      g_menu_section = (g_menu_section + 1) % NSECTIONS; g_menu_item = 0;
    } else if (b == SDL_GAMEPAD_BUTTON_SOUTH) menu_activate();
    else if (b == SDL_GAMEPAD_BUTTON_EAST) menu_close();
    return 1;
  }
  if (g_menu_open && event->type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
      event->button.button == SDL_BUTTON_LEFT) {
    SDL_Window *win = SDL_GetKeyboardFocus();
    int w = 0, h = 0;
    if (win) SDL_GetWindowSize(win, &w, &h);
    if (w > 0 && h > 0) {
      float fx, fy;
      map_surface_point(event->button.x / (float)w,
                        event->button.y / (float)h, &fx, &fy);
      return menu_click(fx, fy);
    }
    return 1;
  }
  if (event->type == SDL_EVENT_FINGER_DOWN ||
      event->type == SDL_EVENT_FINGER_MOTION ||
      event->type == SDL_EVENT_FINGER_UP) {
    event_finger_update((uint64_t)event->tfinger.fingerID,
                        event->tfinger.x, event->tfinger.y,
                        event->type != SDL_EVENT_FINGER_UP);
    if (g_menu_open && event->type == SDL_EVENT_FINGER_DOWN) {
      float fx, fy;
      map_surface_point(event->tfinger.x, event->tfinger.y, &fx, &fy);
      return menu_click(fx, fy);
    }
    return 0; /* no consumir: el host puede querer el evento */
  }
  return 0;
}

static void draw_rect(uint8_t *dst, size_t pitch, int w, int h,
                      int x0, int y0, int x1, int y1, uint32_t rgb, float a) {
  /* Fondo a pantalla completa sin comprimir; paneles del menu si. */
  if (!(x0 == 0 && x1 == w - 1)) { x0 = menu_x(x0); x1 = menu_x(x1); }
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++) blend_px(dst, pitch, w, h, x, y, rgb, a);
}
static void draw_text_left(uint8_t *dst, size_t pitch, int w, int h,
                           int x, int cy, const char *s, uint32_t rgb) {
  int tw = (int)strlen(s) * 4 - 1;
  draw_text(dst, pitch, w, h, x + tw / 2, cy, s, 1, rgb);
}
static void draw_menu(uint8_t *dst, size_t pitch, int w, int h) {
  int gx = game_x();
  g_menu_cx = gx + 128;
  g_menu_xscale = (w > 256) ? 6.0f / 7.0f : 1.0f;
  draw_rect(dst, pitch, w, h, 0, 0, w - 1, h - 1, 0x000000, 0.55f);
  draw_rect(dst, pitch, w, h, gx + 8, 18, gx + 248, 210, 0x141a24, 0.96f);
  draw_rect(dst, pitch, w, h, gx + 8, 18, gx + 248, 20, 0x7a4fd0, 1.0f);
  draw_text(dst, pitch, w, h, gx + 128, 32,
            g_continue_offer ? "CONTINUAR" :
            g_confirm_open ? "CONFIRMAR" :
            g_states_open ? "PAUSA - ESTADOS" : "PAUSA - BIG RUN", 2, 0xffffff);
  for (int i = 0; i < NSECTIONS; i++) {
    int y = MENU_ROW_Y + i * MENU_ROW_H;
    if (i == g_menu_section)
      draw_rect(dst, pitch, w, h, gx + MENU_SEC_X0 - 2, y - 6, gx + MENU_SEC_X1, y + 6,
                0x7a4fd0, 0.9f);
    draw_text_left(dst, pitch, w, h, gx + MENU_SEC_X0 + 2, y, kSections[i].name,
                   i == g_menu_section ? 0xffffff : 0x9fb4c8);
  }
  if (g_states_open) {
    for (int i = 0; i < 9; i++) {
      int y = MENU_ROW_Y + i * MENU_ROW_H;
      if (i == g_states_item)
        draw_rect(dst, pitch, w, h, gx + MENU_ITEM_X0 - 2, y - 6,
                  gx + MENU_ITEM_X1, y + 6, 0x2a3550, 0.95f);
      char buf[48];
      if (i < 4) snprintf(buf, sizeof buf, "GUARDAR SLOT %d%s", i + 1,
                          slot_exists(i) ? " (OCUPADO)" : "");
      else if (i < 8) snprintf(buf, sizeof buf, "CARGAR SLOT %d%s", i - 3,
                               slot_exists(i - 4) ? "" : " (VACIO)");
      else snprintf(buf, sizeof buf, "VOLVER");
      draw_text_left(dst, pitch, w, h, gx + MENU_ITEM_X0 + 2, y, buf,
                     i == g_states_item ? 0xffffff : 0xc8d4e4);
    }
    if (g_states_status[0])
      draw_text(dst, pitch, w, h, gx + 167, 188, g_states_status, 1, 0x7dff7d);
  }
  int sec_count; const MenuItem *sec_items =
      section_items(g_menu_section, &sec_count);
  for (int i = 0; !g_states_open && i < sec_count; i++) {
    int y = MENU_ROW_Y + i * MENU_ROW_H;
    if (i == g_menu_item)
      draw_rect(dst, pitch, w, h, gx + MENU_ITEM_X0 - 2, y - 6, gx + MENU_ITEM_X1, y + 6,
                0x2a3550, 0.95f);
    char buf[48];
    const char *label = sec_items[i].label;
    if (sec_items[i].action == ACT_TOUCH_TOGGLE)
      snprintf(buf, sizeof buf, "TACTIL: %s", g_enabled ? "SI" : "NO");
    else if (sec_items[i].action == ACT_FPS_TOGGLE)
      snprintf(buf, sizeof buf, "MONITOR FPS: %s", g_fps_on ? "SI" : "NO");
    else if (sec_items[i].action == ACT_FULLSCREEN)
      snprintf(buf, sizeof buf, "PANTALLA COMPLETA: %s",
               g_fullscreen_on ? "SI" : "NO");
    else if (sec_items[i].action == ACT_AUTOSAVE_TOGGLE)
      snprintf(buf, sizeof buf, "AUTOGUARDADO AL SALIR: %s",
               g_autosave_on ? "SI" : "NO");
    else if (sec_items[i].action == ACT_AUTOSAVE_CONTINUE)
      snprintf(buf, sizeof buf, "CONTINUAR AUTOGUARDADO%s",
               autosave_exists() ? "" : " (VACIO)");
    else if (sec_items[i].action == ACT_AUTOSAVE_DELETE)
      snprintf(buf, sizeof buf, "BORRAR AUTOGUARDADO%s",
               autosave_exists() ? "" : " (VACIO)");
    else if (sec_items[i].action == ACT_SIZE_DOWN || sec_items[i].action == ACT_SIZE_UP)
      snprintf(buf, sizeof buf, "%s (%d%%)", label, (int)(g_scale * 100));
    else if (sec_items[i].action == ACT_OP_DOWN || sec_items[i].action == ACT_OP_UP)
      snprintf(buf, sizeof buf, "%s (%d%%)", label, (int)(g_opacity * 100));
    else snprintf(buf, sizeof buf, "%s", label);
    draw_text_left(dst, pitch, w, h, gx + MENU_ITEM_X0 + 2, y, buf,
                   i == g_menu_item ? 0xffffff : 0xc8d4e4);
  }
  if (!g_states_open && g_menu_status[0])
    draw_text(dst, pitch, w, h, gx + 167, 188, g_menu_status, 1, 0x7dff7d);
  if (g_confirm_open || g_continue_offer) {
    int item = g_confirm_open ? g_confirm_item : g_continue_item;
    draw_rect(dst, pitch, w, h, gx + 48, 74, gx + 208, 158, 0x0d1119, 0.98f);
    draw_rect(dst, pitch, w, h, gx + 48, 74, gx + 208, 76, 0xd07a4f, 1.0f);
    char q1[48], q2[48];
    if (g_continue_offer) {
      snprintf(q1, sizeof q1, "HAY UN AUTOGUARDADO");
      snprintf(q2, sizeof q2, "SEGUIR DONDE IBAS");
    } else if (g_confirm_kind == 1) {
      snprintf(q1, sizeof q1, "SLOT %d OCUPADO", g_confirm_slot + 1);
      snprintf(q2, sizeof q2, "SOBRESCRIBIRLO");
    } else {
      snprintf(q1, sizeof q1, "CARGAR SLOT %d", g_confirm_slot + 1);
      snprintf(q2, sizeof q2, "SE PIERDE LO ACTUAL");
    }
    draw_text(dst, pitch, w, h, gx + 128, 90, q1, 1, 0xffffff);
    draw_text(dst, pitch, w, h, gx + 128, 100, q2, 1, 0xc8d4e4);
    const char *rows[2];
    rows[0] = g_continue_offer ? "CONTINUAR" : "SI, CONFIRMAR";
    rows[1] = g_continue_offer ? "EMPEZAR DE NUEVO" : "CANCELAR";
    for (int i = 0; i < 2; i++) {
      int y = 118 + i * 18;
      if (i == item)
        draw_rect(dst, pitch, w, h, gx + 58, y - 7, gx + 198, y + 7,
                  0x7a4fd0, 0.95f);
      draw_text(dst, pitch, w, h, gx + 128, y, rows[i], 1,
                i == item ? 0xffffff : 0xc8d4e4);
    }
  }
  draw_text(dst, pitch, w, h, gx + 128, 198,
            "ESC/MENU CERRAR - FLECHAS Y ENTER", 1, 0x8fa3ba);
  draw_text(dst, pitch, w, h, gx + 128, 206,
            g_touch_allowed ? "TACTO/RATON: TOCA UNA OPCION"
                            : "RATON: CLIC EN UNA OPCION", 1, 0x8fa3ba);
  g_menu_xscale = 1.0f;
}
