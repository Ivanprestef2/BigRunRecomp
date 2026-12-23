# Android: interfaz y controles táctiles (estado honesto)

## Lo que hay hoy

- **Launcher (recomp-ui)**: verificado con captura en escritorio — ROM
  verificada, Browse For ROM, Player 1 gamepad/configure, Settings, Mods
  y PLAY. recomp-ui tiene presentación de menús *touch-friendly* opt-in
  (`RECOMP_RUNTIME_UI_PRESENTATION_TOUCH_FRIENDLY` en
  `recomp-ui/src/recomp_runtime_ui.h`): filas y botones más grandes,
  pensados para dedo. Es solo menús, no controles de juego.
- **Host Android del framework**: `snesrecomp/runner/src/desktop/android_host.c`
  expone la entrada ya lista para una capa táctil:
  - `snesrecomp_android_input(uint32_t mask)`: botones del pad 1 (12 bits).
  - `snesrecomp_android_pause(int)`, `snesrecomp_android_quit(void)`.
  - `android_present.c`: presentación en Android.

## Implementado (2026-12-19)

Overlay táctil propio del título en `src/touch_overlay.c`, sin tocar el
framework: cruceta izquierda (arriba/abajo = marchas), A/B/X/Y, L/R,
Select/Start; multitáctil real (dedos SDL sondeados cada frame y ORados
al pad 1 en `frame_begin`, sin interferir con teclado/mando/launcher);
modo edición con botón EDIT: arrastrar mueve cada botón, RESET restaura,
-/+ tamaño, O-/O+ opacidad, DONE guarda en `touch.ini`. Activo por
defecto en Android; en escritorio con `BIGRUN_TOUCH=1` (ratón incluido
para probar). Monitor FPS pequeño arriba a la izquierda, activable con
`BIGRUN_FPS=0/1`, `fps=` en touch.ini o tecla F10.

Pendiente de verificar en teléfono real (sin SDK/NDK aquí, no hay APK
todavía): que el overlay se vea y responda bien en Android.

## Lo que NO hay todavía

- **No existe gamepad en pantalla** (overlay táctil de juego) ni en
  snesrecomp ni en recomp-ui en los commits fijados: no hay manejo de
  eventos de dedo (`SDL_EVENT_FINGER_*`) ni dibujo de botones virtuales.
  No se afirma control táctil hasta verlo funcionando en un teléfono.
- Tampoco hay aún proyecto Gradle del título, así que no hay APK
  (ver `docs/BUILDS.md`).

## Base preparada para el overlay

Cuando se cree el proyecto Android, la vista táctil (Kotlin/Java sobre
SDL) solo tiene que componer la máscara y llamar a
`snesrecomp_android_input(mask)` en cada cambio de dedo. Mapeo de bits
(el mismo del pad SNES en el framework):

| Botón  | Bit   | Uso en Big Run        |
|--------|-------|-----------------------|
| B      | 0x001 | Frenar                |
| Y      | 0x002 | Frenar (alternativo)  |
| Select | 0x004 | —                     |
| Start  | 0x008 | Pausa / confirmar     |
| Arriba | 0x010 | Marcha baja           |
| Abajo  | 0x020 | Marcha alta           |
| Izquierda | 0x040 | Dirigir            |
| Derecha   | 0x080 | Dirigir               |
| A      | 0x100 | Acelerar              |
| X      | 0x200 | Acelerar (alternativo)|
| L      | 0x400 | —                     |
| R      | 0x800 | —                     |

Diseño previsto (tipo VRally3): cruceta a la izquierda, A/B grandes a la
derecha (acelerar/frenar), X/Y encima, L/R en esquinas superiores,
Start/Select pequeños abajo, y botón de pausa que llame a
`snesrecomp_android_pause(1)`. Activación automática en Android y
opción para ocultarlo si hay mando físico.

## Pendiente

1. Proyecto Gradle del título + dependencias fijadas (APK debug).
2. Overlay táctil sobre la API anterior.
3. Prueba en teléfono real: launcher, conducción con dedo, pausa.

## Actualización: APK generado

Ya existe proyecto Gradle (`android/`) y `COMPILAR-TODO.sh android`
genera el APK (arm64-v8a, minSdk 28, firma debug local) verificado
con aapt2/apksigner y sin ROM dentro. El overlay táctil movible va
activo por defecto en Android. Falta la prueba en teléfono real:
instalar el APK, seleccionar la copia en el launcher, conducir con
el overlay y mover botones en modo EDIT.

## Menú de pausa por secciones

ESC en escritorio, botón **MENU** del overlay en Android (o tecla
atrás/menú, o botón guía del mando) abre un menú de pausa propio del
título con pausa real del juego, navegable con flechas/Enter, ratón,
tacto y cruceta del mando:

- **Juego**: continuar, guardado/estados, launcher completo, salir.
- **Controles**: mover botones táctiles (modo edición), táctil sí/no,
  tamaño, opacidad, restablecer, remapeo teclado/mando (launcher).
- **Pantalla**: pantalla completa, tamaño de ventana, monitor FPS.
- **Audio**: volumen +/-, ajustes de audio (launcher).
- **Guardado**: estados guardar/cargar (menú del host, F11), guardar
  configuración. El cartucho no tiene SRAM: usa estados.
- **FPS**: monitor sí/no (también F10).

El launcher completo también se puede reabrir en juego con Ctrl+L o
Select+L3 (`in_game_launcher` del host). Las filas que invocan acciones
del host usan sus atajos por defecto (F11, Ctrl+L, Alt+Enter, Ctrl+↑/↓,
teclado numérico +/-); si remapeaste esos atajos en `config.ini`, la
fila sigue tu remapeo o no actúa.

## Arranque Android: SDL3 estático en libmain.so

SDL3 va enlazado estáticamente dentro de `libmain.so`; el APK no lleva
`libSDL3.so`. Por eso la actividad es propia
(`org.bigrunrecomp.app.MainActivity`, extiende `SDLActivity`) y
sobrescribe `getLibraries()` devolviendo solo `{"main"}`. Con la
`SDLActivity` por defecto la app moría al abrir en el teléfono con
`dlopen failed: library "libSDL3.so" not found` (visto en hardware real
el 2026-12-20). `scripts/build-android.sh` verifica tras compilar que
el manifiesto declara `MainActivity` y que el APK lleva
`lib/arm64-v8a/libmain.so`.

## Pantalla negra al abrir (2026-12-20) y corrección

Tras corregir `libSDL3.so`, en teléfono real la app se quedaba en
negro y se cerraba sola sin mensaje. Causa raíz encontrada en código:
la plataforma SDL3 de recomp-ui (`launcher_platform_sdl3.c`) pedía un
contexto OpenGL de escritorio 3.3 core también en Android, donde solo
hay GLES. `SDL_GL_CreateContext` fallaba, el launcher devolvía
UNAVAILABLE y el host caía a un resolver de ROM de consola que en
Android no puede funcionar: salida silenciosa. La ruta SDL2 del mismo
launcher sí tenía rama GLES2/Android; la SDL3 no.

Correcciones:

- `patches/recomp-ui-android-sdl3-gles2.patch` (lo aplica
  `scripts/build-android.sh` de forma idempotente): contexto GLES2 en
  Android, orientación horizontal, ventana fullscreen y escala de
  layout que mantiene alcanzable el launcher en un teléfono.
- Assets del launcher dentro del APK (`assets/launcher-assets/`,
  fuentes e imágenes SNES de recomp-ui); `MainActivity` los extrae a
  `filesDir/assets/` antes de arrancar SDL, que es donde recomp-ui
  los busca en Android. Antes no iban en el APK.
- Selector de ROM real: `src/android_bridge.c` registra el callback
  que recomp-ui espera en Android y llama por JNI a
  `MainActivity.pickRomFileBlocking()` — selector de documentos SAF
  (`ACTION_OPEN_DOCUMENT`, sin permisos de almacenamiento); la copia
  elegida se importa a `filesDir/rom/` y el launcher la verifica por
  hash. Sin esto, "Browse For ROM" no podía abrir el selector.
- Nada de cierre silencioso: log con tag `BigRunRecomp`
  (`adb logcat -s BigRunRecomp`), archivo `bigrun.log` y
  `bigrun-crash.log` en los datos internos, y diálogo visible con el
  motivo si el host termina con error.
- `sram_path = NULL`: Big Run no tiene SRAM; los estados son el
  guardado.

Verificado aquí: APK sin código recompilado (exit 0), contenido con
assets + `libmain.so` arm64, aapt2 (versionCode 2, minSdk 28,
targetSdk 35, MainActivity lanzable), apksigner v2 válido, métodos
SAF/error presentes en el dex. No hay emulador en esta máquina: la
confirmación final es en teléfono real — instalar encima, abrir,
debe salir el launcher; Browse For ROM debe abrir el selector del
sistema; elegir la copia, PLAY y conducir con el overlay. Si algo
falla, capturar `adb logcat -s BigRunRecomp` o el diálogo de error.

## Prueba en teléfono: negro tras SAF, vertical y desfase táctil

El launcher ya abría y detectaba el juego, pero en teléfono real:
(1) tras elegir la ROM en el selector quedaba negro hasta cerrar y
reabrir; (2) el juego arrancaba en vertical; (3) los botones táctiles
no coincidían con los dedos.

Causas y correcciones (versionCode 3):

- **Negro tras SAF:** al pasar el selector de documentos a primer
  plano, Android destruye la superficie GL del launcher y el hilo SDL
  estaba bloqueado esperando el resultado; al volver, el contexto
  ImGui/GLES quedaba inválido. Ahora el puente nativo persiste la
  copia importada en `rom.cfg` (almacenamiento interno) y la app se
  **reinicia automáticamente con aviso** («Copia importada.
  Reiniciando para aplicarla…»); el launcher reabre con la ROM
  detectada y verificada, sin cierre manual. Cancelar el selector
  también reinicia con aviso.
- **Vertical:** el manifest pedía `sensorLandscape`, pero SDL
  sobrescribe la orientación al crear cada ventana: sin hint de
  orientaciones pide `FULL_USER` para ventanas resizables, y el hint
  del launcher no sobrevive al `SDL_Quit` entre launcher y juego.
  Ahora: hint `LandscapeLeft LandscapeRight` desde el arranque
  nativo, `MainActivity.setOrientationBis()` impone
  `SCREEN_ORIENTATION_SENSOR_LANDSCAPE` ignorando la petición de SDL,
  y al adjuntar la ventana del juego se fuerza pantalla completa.
- **Desfase táctil:** los botones se dibujan dentro del frame
  256x224, que el presentador encaja centrado 4:3 (letterbox/
  pillarbox), pero el tacto se leía normalizado a la ventana entera.
  El título registra el viewport real vía `compute_viewport` y
  deshace el encaje (`fx = (tx - vx) / vw`) para dedos, ratón y
  clics del menú. Prueba: `tools/test_touch_transform.c` (pillarbox
  horizontal, letterbox vertical, exacto, banda negra).

Verificado aquí: transformada con prueba unitaria OK; APK sin código
recompilado exit 0; aapt2 versionCode 3, `screenOrientation=6`
(sensorLandscape), MainActivity lanzable; dex con
`restartAfterPicker`/`setOrientationBis`; apksigner válido; sintaxis
de escritorio de los archivos tocados OK. Sin emulador: la
confirmación final es en teléfono — instalar encima (versionCode 3),
Browse For ROM, elegir la copia, esperar el reinicio automático con
aviso, PLAY en horizontal y comprobar que cada botón responde donde
se toca.

## Controles a pantalla completa y rendimiento (versionCode 4)

Ivan probó en su teléfono: jugable, pero lento y con los botones
confinados a la zona 4:3. Correcciones estilo VRally3:

- **Overlay a ventana completa:** con el overlay activo,
  `prepare_frame` ensancha el frame presentado al aspecto de la
  ventana (alto 224, PAR 7/6) y `draw_frame` compone el juego
  256x224 centrado y fiel 4:3, con bandas laterales donde viven los
  botones. Diseño por defecto en las bandas (cruceta izquierda,
  A/B/X/Y derecha, L/R arriba); EDIT arrastra a cualquier punto de
  la pantalla, tamaño/opacidad y persistencia en `touch.ini`
  (`layout=2`; un `touch.ini` viejo conserva ajustes pero no
  posiciones). Tacto = coordenadas de ventana, identidad exacta.
  El menú de pausa se dibuja centrado sobre el juego y sus clics se
  convierten a coordenadas del panel.
- **Rendimiento:** el anillo de rewind capturaba un snapshot completo
  de la máquina cada 6 frames y competía con el intérprete en el
  teléfono. Apagado por defecto (`after_config`,
  `BIGRUN_REWIND=1` lo reactiva). Medido en esta VM (Xvfb, misma
  ruta de conducción, 12.060 frames, overlay activo): intérprete
  186,8 s antes → 153,0 s después (64,6 → 78,8 fps de pared,
  ~18 % más rápido); AOT 150,2 s (80,3 fps), 526.197 despachos
  nativos, 0 misses en ambas. La medida final es el teléfono.
- **Qué usar:** AOT (`./COMPILAR-TODO.sh todo|android` desde tu
  copia) para jugar rápido en tu máquina/teléfono; sin-código
  (`dist`) para repartir, algo más lento por el intérprete.

## Compilar al escoger la ROM: PC sí, Android diseño

Ivan propuso que cada jugador compile en su propio cel o PC al escoger
su ROM, sin depender de Linux, para rendimiento completo.

### PC (Linux/Windows): implementado (`setup`)

El framework ya traía Generate & rebuild, pero nunca se conectaba en
nuestras builds: faltaba definir `SNESRECOMP_HOST_HAS_CODEGEN` en
CMakeLists.txt. Corregido (solo escritorio).

`./COMPILAR-TODO.sh setup` genera ZIPs Linux/Windows con el binario
intérprete (sin código del juego) + el árbol fuente sin `src/gen`.
Al abrirlo, el launcher encuentra el árbol junto al ejecutable
(`snesrecomp/snesrecomp_cli.py` + `recomp/bank00.cfg`), el jugador
escoge su ROM y puede jugar ya interpretado o pulsar Generate &
rebuild: genera el código desde su copia, compila con cmake +
compilador C + python3 de su máquina (o el pack cmake-clang que el
host descarga a la caché compartida) y relanza el binario AOT local.
Nada generado se reparte: todo nace y queda en el PC del jugador.

### Android: opciones evaluadas, ninguna cabe en una pasada

- **JIT/dynarec 65816->ARM64 en memoria**: es lo que haría un
  emulador rápido. Bloqueos: Android moderno impone W^X (memoria
  escribible no ejecutable y viceversa; hay que alternar protección
  por bloque), y el intérprete actual (`interp816.c`, 2716 líneas,
  bus por callbacks con timing por ciclo) no tiene ganchos de bloque:
  un dynarec correcto con timing de bus, DMA/HDMA y APU es un proyecto
  de framework de semanas, no un parche del título.
- **Caché AOT en el dispositivo con traductor propio**: mismo
  traductor que el JIT pero escribiendo un `.so` en almacenamiento
  interno y cargándolo con dlopen. Evita W^X en memoria pero no el
  trabajo del traductor ni la validación contra el intérprete.
- **Empaquetar clang en el APK**: el pack cmake-clang de escritorio
  ronda 800 MB; un clang ARM64 + sysroot + cmake/ninja/python en el
  APK serían cientos de MB, con licencias que revisar y compilación
  de ~530 archivos en el teléfono (minutos y calor) para ganar el
  ~2 % que AOT ganó al intérprete en la VM con render software.
  Desproporcionado.
- **Caché de bloques decodificados en el intérprete**: la opción
  viable a medio plazo. Predecodificar opcode+operandos+modo por PC
  en ROM (inmutable) y reutilizar; exige tocar `interp816.c` del
  framework (submódulo) con su batería de pruebas, no un parche
  local sin verificar. Queda como siguiente paso de rendimiento
  Android, medido contra la ruta de conducción.

Mientras tanto, Android rápido = AOT compilado en Mint con el sh
(`./COMPILAR-TODO.sh android` desde tu copia), y repartible =
sin-código intérprete con rewind apagado y overlay a ventana
completa.

## Pantalla completa immersive y autoguardado (2026-12-22)

- **Immersive real** en launcher y juego: `MainActivity.applyImmersive()`
  oculta barras de estado/navegación (WindowInsetsController en
  API 30+, flags immersive sticky en 28-29), barras transitorias al
  deslizar desde el borde, dibujo en el notch (shortEdges) y
  decorFitsSystemWindows=false. Se reaplica en onCreate/onResume/
  onWindowFocusChanged (SDL toca las barras al crear ventanas y tras
  el SAF). Preferencia en SharedPreferences, defecto activada.
- **Toggle bidireccional** desde Menú → Pantalla → «PANTALLA
  COMPLETA: SI/NO»: invierte el estado solicitado persistido y lo
  aplica a SDL + Java en ambos sentidos (el fallo anterior: tecla
  sintética Alt+Enter, entraba y no volvía por desincronía). Al
  desactivarlo vuelven las barras, SDL recibe el nuevo tamaño y el
  viewport/tacto se recalcula. Landscape siempre.
- **Autoguardado**: `autosave.sav` propio al salir/cerrar/pasar a
  segundo plano (event watch), oferta de continuar al arrancar,
  activar/desactivar y borrar en Menú → Guardado. Confirmación
  propia antes de sobrescribir o cargar un slot ocupado.

## Oscilacion 15 fps + overlay barato (2026-12-22, versionCode 14)

- Blend del overlay reescrito: alfa/componentes precalculados por
  forma, span de circulo por fila, sin bounds-check ni float por
  pixel (botones ~1,75x en microbench, resultado entero identico).
  Barras MENU/EDIT y caja FPS con blend_rect; bandas con plantilla.
- Cobertura AOT exhaustiva: 254 raices/332 AOT (antes 143/215).
  El AOT compilado con el sh es la ruta rapida en Android; el APK
  sin-codigo es interprete y puede oscilar en telefonos modestos.

## Doble pacing Android (2026-12-22, versionCode 16)

- Ivan confirmo con APK AOT compilado por el: PC perfecto, Android
  baja fps y juego/audio se alentan. Sospechoso principal: doble
  pacing. El host pacea el guest con su timer y el presentador
  SDL/GLES ademas esperaba vsync del panel (config On, refresco
  ~60 Hz); perder un refresco cuesta uno o dos enteros: 60->30->15
  en camara lenta. Parche de titulo
  `patches/snesrecomp-android-vsync0-timer-pacing.patch`:
  `VSyncInterval()` devuelve 0 en Android, manda el timer. PC sin
  cambio.
- Sondeo tactil sin asignaciones por frame: en cuanto un dedo llega
  por evento, `collect_points` deja de llamar
  `SDL_GetTouchDevices/Fingers` (asignan listas cada frame) y en
  Android no se sondea raton.
- Log ligero de rendimiento: cada ~300 frames una linea
  `BigRunRecomp perf: ...` (intervalo medio/maximo, fps, tiempo de
  dibujo del overlay, refresco, ventana) visible con
  `adb logcat -s BigRunRecomp`. `BIGRUN_PERF_LOG=0` lo apaga.

## Reanudacion tras pausa/carga (2026-12-22, versionCode 17)

- Ivan: bajones sobre todo tras pausa->continuar y tras pantalla de
  carga/mapa de zona; luego baja a cada rato. PC perfecto.
- Causa probable: al reanudar no se limpiaba la cola de audio
  (~128 ms llena) ni el reloj de pacing; el productor de audio
  esperaba al consumidor en cada frame. En cargas el guest corre
  por encima de tiempo real, llena la cola y esa espera frenaba el
  guest despues de la carga.
- Parche `patches/snesrecomp-android-resume-audio-clock.patch`:
  al reanudar, `ResetAudioTimeline()` + `g_reset_clock`; backlog
  de audio >256 ms se descarta en vez de bloquear al guest. Ritmo
  guest sin cambio. Nacio solo Android (versionCode 17) y se
  extendio a PC Linux/Windows el mismo dia a peticion de Ivan,
  para PCs menos potentes donde el mecanismo tambien puede frenar;
  `tools/migrate_resume_patch.py` migra arboles con la version
  Android-only ya aplicada. Android no cambia (versionCode 17).
- Log perf con eventos: `evento=pausa`, `evento=reanudar`,
  `evento=hueco_pausa_o_carga`, `evento=carga_backlog_audio_descartado`,
  ademas de la linea cada ~300 frames.

## Desacople lógica/audio de presentación (v18, 2026-12-23)

Ivan: con AOT v17 seguían las bajadas en Android (PC perfecto). Ataque
profundo, sin sistema dinámico opaco:

- Parche `snesrecomp-android-decouple-present-audio.patch`: sin estado,
  cada frame se juzga por su retraso al despachar. Tarde (>1/4 de
  periodo) con deuda recuperable (<250 ms) = frame solo lógica: sin
  raster, sin captura, sin presentar; la deuda acotada se conserva para
  recuperar el ritmo real. Se presentan menos frames; el guest y el
  tono del audio no se ralentizan. En PC solo con
  `SNESRECOMP_DECOUPLE_PRESENT=1` (pruebas); PC normal sin cambio.
- Audio Android: el productor nunca bloquea al guest esperando al
  consumidor; el colchón absorbe y solo el backlog >256 ms se descarta.
- Log perf también a `bigrun-perf.log` (tope 256 KB) y menú
  FPS → «EXPORTAR LOG RENDIMIENTO» lo copia a Descargas sin PC/adb.
- Medido VM, 1200 frames con 2 procesos ocupando CPU:
  sin desacople 30,7 s (39,1 fps guest), con desacople 22,3 s
  (53,8 fps guest), contadores guest idénticos, 0 misses.
- Pendiente honesto: confirmación en el teléfono de Ivan; si sigue,
  exportar el log desde el menú y mandarlo.

## Efectos de sonido perdidos (v19, 2026-12-23)

Ivan: algunos efectos (selección en menús) no se escuchaban en Android.

- Captura WAV de ruta de menús en VM: idéntica con/sin fastpath SPC y
  con chequeo del clasificador de puertos; energía por bandas similar a
  la ruta LLE de referencia. Las voces de efecto (6/7) sí reciben KON.
  El SPC/DSP genera el efecto; se perdía en la entrega Android.
- Causa: con el desacople v18, una ráfaga de recuperación podía llenar
  la cola >256 ms y el descarte de backlog limpiaba toda la entrega
  (puente + stream SDL), llevándose efectos cortos dentro del trozo.
- Parche `snesrecomp-audio-preserve-sfx-backlog.patch`: puente de audio
  con capacidad doble (640 ms, mismo objetivo de llenado/latencia),
  espera acotada de 12 ms para drenar antes de descartar en Android y
  descarte solo con backlog extremo >512 ms. Ritmo guest sin cambio.

## Efectos de menú también en PC (v20, 2026-12-23)

Ivan: también en PC faltaban efectos (ej. escoger ayudante en
SELECT STAFF); aún no probaba v19. La espera acotada de 12 ms de
preserve-sfx era Android-only (`#if defined(__ANDROID__)`); en PC el
productor esperaba hasta 250 ms y el descarte de backlog >512 ms
podía llevarse efectos cortos igual. v20 quita el guard: misma
espera acotada y descarte solo extremo en Android, Linux y Windows.
Puente 640 ms ya era común. Migración v19→v20 en
`tools/migrate_resume_patch.py` (probada: árbol v19 simulado queda
idéntico al v20, idempotente). versionCode 20.
