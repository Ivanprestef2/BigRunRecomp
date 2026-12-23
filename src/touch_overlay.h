#ifndef BIGRUN_TOUCH_OVERLAY_H
#define BIGRUN_TOUCH_OVERLAY_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

/* Overlay táctil movible + monitor FPS de Big Run (código del título,
 * no del framework). Activo por defecto en Android; en escritorio con
 * BIGRUN_TOUCH=1 o enabled=1 en touch.ini. FPS: BIGRUN_FPS=0/1,
 * fps= en touch.ini, o tecla F10 durante el juego. */
bool BigRunTouchFrameBegin(uint32_t *inputs);
/* Transformada superficie -> frame: el overlay se dibuja DENTRO del frame
 * 256x224, que el presentador encaja centrado (letterbox/pillarbox 4:3) en
 * la ventana. El tacto SDL viene normalizado a la ventana entera, así que
 * hay que deshacer el encaje: fx = (tx - vx) / vw, con vx/vw fracciones
 * del viewport presentado. Sin viewport válido (vw/vh <= 0) es identidad.
 * Función pura: la prueba tools/test_touch_transform.c. */
static inline void BigRunTouchMapPoint(float tx, float ty,
                                       float vx, float vy,
                                       float vw, float vh,
                                       float *fx, float *fy) {
  if (vw > 0.0f && vh > 0.0f) {
    *fx = (tx - vx) / vw;
    *fy = (ty - vy) / vh;
  } else {
    *fx = tx;
    *fy = ty;
  }
}
/* Ventana completa estilo VRally3: prepare_frame ensancha el frame al
 * aspecto de la ventana y compute_viewport lo presenta sin letterbox;
 * el juego 4:3 va centrado y los botones viven en las bandas. */
void BigRunTouchPrepareFrame(int drawable_w, int drawable_h,
                             int *frame_w, int *frame_h);
/* Ancho del frame presentado (alto 224) para el aspecto de la ventana:
 * fw*7/6/224 = dw/dh, acotado a [256,640] y par. Función pura. */
static inline int BigRunTouchFrameWidth(int drawable_w, int drawable_h) {
  if (drawable_w <= 0 || drawable_h <= 0) return 256;
  int fw = (int)(192.0 * drawable_w / drawable_h + 0.5);
  if (fw < 256) fw = 256;
  if (fw > 640) fw = 640;
  return fw & ~1;
}
/* Impacto dedo->botón en coords normalizadas del frame: r es fracción
 * del ALTO; dx se pasa a unidades de alto con el aspecto del frame.
 * Función pura: la prueba tools/test_touch_transform.c. */
static inline int BigRunTouchHitButton(float x, float y,
                                       float bx, float by, float r,
                                       float scale,
                                       int frame_w, int frame_h) {
  if (frame_w <= 0 || frame_h <= 0) return 0;
  float aspect = (float)frame_w / (float)frame_h;
  float dx = (x - bx) * aspect, dy = y - by;
  float rr = r * scale;
  return dx * dx + dy * dy <= rr * rr;
}
/* Impacto en barra de interfaz (MENU/EDIT/RESET/...): la barra se
 * dibuja con semiancho 0.085*alto y semialto 0.04*alto, centrada en
 * (cx,cy) normalizado. El hit debe ser EXACTAMENTE ese rectángulo;
 * antes las zonas de la barra de edición eran fijas 0.25..0.75 y en
 * frame ancho no coincidían con lo dibujado. Función pura. */
static inline int BigRunTouchHitBar(float x, float y, float cx, float cy,
                                    int frame_w, int frame_h) {
  if (frame_w <= 0 || frame_h <= 0) return 0;
  float hw = 0.085f * (float)frame_h / (float)frame_w;
  float dx = x - cx; if (dx < 0) dx = -dx;
  float dy = y - cy; if (dy < 0) dy = -dy;
  return dx <= hw && dy <= 0.04f;
}
/* Fila del menú de pausa para un y en coords 256x224: las filas se
 * dibujan centradas en 46+i*15 con semialto 6; el clic debe caer en
 * la fila cuyo centro está más cerca. Antes row=(y-46)/15 desplazaba
 * media fila: tocar la mitad superior de una opción activaba la
 * anterior o ninguna. Devuelve -1 fuera de filas. Función pura. */
static inline int BigRunMenuRowAt(int y, int count) {
  int row = (y - 46 + 7) / 15;
  if (y < 46 - 7 || row < 0 || row >= count) return -1;
  return row;
}
/* Submenu de estados del menu de pausa (propio, tactil): filas
 * 0-3 guardar slot fila, 4-7 cargar slot fila-4, 8 volver.
 * Devuelve accion codificada: 0-3 guardar, 4-7 cargar, 8 volver,
 * -1 fuera. Funcion pura para la prueba unitaria. */
static inline int BigRunStatesRowAction(int row) {
  return (row >= 0 && row <= 8) ? row : -1;
}
/* El gesto Select+R del host abre su navegador modal de estados, que
 * no escucha tacto (PumpOverlayEvents solo teclado/mando): en cel sin
 * mando no hay salida. El overlay tactil nunca entrega esa combinacion
 * al guest/host; con mando fisico sigue disponible y B sale. */
static inline uint32_t BigRunTouchStripStateGesture(uint32_t mask) {
  if ((mask & 0x004u) && (mask & 0x800u)) mask &= ~0x800u; /* SEL+R */
  return mask;
}
/* Dedos ignorados hasta soltar tras cerrar menu/cargar estado: el
 * dedo que confirmo no debe pulsar botones del juego ni reabrir.
 * Funcion pura para la prueba unitaria. */
static inline int BigRunTouchIdIgnored(uint64_t id, const uint64_t *ids,
                                       int count) {
  for (int i = 0; i < count; i++) if (ids[i] == id) return 1;
  return 0;
}
/* Confirmacion de slots: guardar sobre ocupado y cargar un slot
 * ocupado (se pierde el progreso actual) piden confirmacion propia;
 * guardar en vacio no, y cargar vacio solo avisa. Funcion pura. */
static inline int BigRunConfirmNeeded(int is_load, int slot_occupied) {
  (void)is_load;
  return slot_occupied != 0;
}
/* Dialogo de confirmacion / oferta de continuar: dos filas centradas
 * en y=118 (confirmar/continuar) e y=136 (cancelar/nuevo), semialto 7.
 * La seleccion por defecto es CANCELAR (1): un Enter accidental no
 * sobrescribe ni carga. Funcion pura para la prueba unitaria. */
static inline int BigRunConfirmRowAt(int y) {
  if (y >= 111 && y <= 125) return 0;
  if (y >= 129 && y <= 143) return 1;
  return -1;
}
#define BIGRUN_CONFIRM_DEFAULT 1
/* Autoguardado: solo con la opcion activa, con la partida ya en
 * marcha (frame_begin visto un rato: en el launcher no hay estado
 * que guardar) y sin oferta de continuar pendiente de resolver (no
 * pisar el autoguardado viejo con el arranque nuevo sin decidir).
 * Funcion pura. */
static inline int BigRunAutosaveShouldSave(int enabled, int frames_seen,
                                           int continue_offer_pending) {
  return enabled && frames_seen >= 60 && !continue_offer_pending;
}
/* Pantalla completa: el estado UI es el SOLICITADO y persistido, y
 * alternar lo invierte siempre. El fallo reportado: el boton cambiaba
 * una vez (tecla sintetica Alt+Enter al host) y ya no volvia, porque
 * el estado real de SDL/Android y el que creia la UI se desincronizaban.
 * Ahora cada toque invierte el solicitado y se aplica en ambos
 * sentidos (SDL + immersive Java). Funcion pura. */
static inline int BigRunFullscreenToggle(int requested) {
  return requested ? 0 : 1;
}
/* Android: el host ya pacea el guest con su timer a la frecuencia de
 * simulacion. Si el presentador SDL/GLES ademas espera vsync del
 * panel, hay doble pacing: perder un refresco cuesta uno o dos
 * enteros y la caida se ve 60->30->15 con juego/audio en camara
 * lenta (PC OpenGL no lo sufre). Intervalo 0 en Android; el timer
 * manda. Funcion pura para la prueba unitaria. */
static inline int BigRunAndroidVsyncInterval(void) { return 0; }
/* Log de rendimiento ligero: una linea cada 300 frames. */
static inline int BigRunPerfLogDue(int frames_in_window) {
  return frames_in_window >= 300;
}
/* Hueco entre frame_begin >250 ms = pausa o carga/mapa: no es un
 * frame lento, es reanudacion. El log perf lo registra como evento y
 * reinicia la ventana para no contaminar la media siguiente. */
static inline int BigRunPerfIntervalIsGap(unsigned long long interval_ns) {
  return interval_ns > 250000000ull;
}
/* Desacople Android: frame despachado tarde (>1/4 periodo) con deuda
 * recuperable (<250 ms) = solo logica, sin presentar. Sin estado:
 * cada frame se juzga solo; la recuperacion es inmediata. Pura. */
static inline int BigRunLogicOnlyFrame(double lateness_s, double sim_hz) {
  return sim_hz > 0 && lateness_s > 0.25 / sim_hz && lateness_s < 0.25;
}
struct SnesDisplayViewport;
void BigRunTouchComputeViewport(int frame_w, int frame_h,
                                int drawable_w, int drawable_h,
                                struct SnesDisplayViewport *viewport);
/* Android: horizontal + pantalla completa al crear la ventana del juego. */
struct SDL_Window;
void BigRunAttachWindow(struct SDL_Window *window);
/* Menú de pausa por secciones: ESC/MENU/atrás, pausa real vía poll_pause. */
union SDL_Event;
int BigRunMenuHandleEvent(const union SDL_Event *event);
int BigRunMenuPollPause(int paused);
int BigRunTouchDrawFrame(uint8_t *dst, size_t pitch, const uint8_t *field,
                         int frame_w, int frame_h, double alpha);
/* Pseudo-hi-res ($2133 bit 3): Big Run lo usa en carrera nocturna y
 * mapa para transparencia por columnas 512 (main/sub alternadas).
 * Sin este hook el host no enlaza la superficie sub y el efecto se
 * pierde: laterales solidos oscuros con ovalo de faros recortado. */
typedef struct SnesHiresField SnesHiresField;
int BigRunTouchDrawHiresFrame(uint8_t *dst, size_t pitch,
                              const SnesHiresField *field,
                              int frame_w, int frame_h, double alpha);
#endif
