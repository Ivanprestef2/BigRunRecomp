# Auditoría UI vs implementado (para decidir con Ivan)

Estado a 2026-12-22. Ivan decidió: «Quita lo que no hace nada y oculta
Save/Mods». Decisión aplicada ese mismo día (ver «Aplicado» abajo);
Settings avanzados no se tocaron y no se añadió ninguna función.

## Menú de pausa (ESC/MENU) — nuestro código

Funcionan (verificado en código y smoke VM; tacto en teléfono
pendiente de Ivan): Continuar, Guardado/Estados (submenú propio
táctil, ver abajo), Launcher completo
(Ctrl+L), Salir, Editar layout completo, Táctil sí/no, Tamaño ±,
Opacidad ±, Restablecer táctil, Monitor FPS sí/no, Guardar
configuración.

Arreglados en esta pasada (antes no hacían nada en el menú):
Pantalla completa, Ventana ± y Volumen ± — las teclas sintéticas
que invocan al host las consumía el propio menú. También filas del
menú desplazadas media fila y zonas de la barra de edición que no
coincidían con lo dibujado en frame ancho.

Filas informativas que no hacían nada — QUITADAS (decisión de Ivan):
- Guardado → «SIN SRAM: USA ESTADOS»: fuera; Guardado queda con
  Estados y Guardar configuración.
- FPS → «TAMBIEN CON F10»: fuera; FPS queda con Monitor FPS sí/no
  (F10 sigue funcionando, está documentado).

Dependen de atajos del host: si el jugador remapeó F11/Ctrl+L/
Alt+Enter/Ctrl+flechas/numérico en config.ini, esas filas siguen su
remapeo o no actúan. Sugerencia: invocar acciones del host por API
en vez de teclas sintéticas cuando el framework lo exponga.

## Launcher (recomp-ui)

Programado y usado: Browse For ROM (SAF en Android), verificación
por hash, Player 1 + Configure (remapeo), Settings, PLAY,
Skip launcher on boot, Generate & rebuild en builds setup.

Aplicado (decisión de Ivan 2026-12-22):
- Mods: botón oculto en el dashboard del launcher vía parche de
  título `patches/recomp-ui-hide-mods-ui.patch` (el framework prohíbe
  desactivar Mods: `SNESRECOMP_ENABLE_MODS=OFF` es error fatal, así
  que el loader/provider quedan intactos y solo se quita la entrada;
  las rutas de error internas aún pueden abrir la página). Lo aplican
  idempotentemente `COMPILAR-TODO.sh` y `scripts/build-android.sh`.
- Save Import/Clear: ya estaba oculto por configuración del título
  (`sram_path = NULL` en `src/main.c`; recomp-ui solo dibuja el panel
  SAVES si hay SRAM). Verificado en código; sin cambio necesario.

A revisar con Ivan:
- Netplay: no está compilado en este target; si el launcher lo
  muestra en alguna build, no funcionará. Verificar en teléfono.
- Settings avanzados del framework (shaders/filtros/aspecto):
  heredados de recomp-ui, no probados uno a uno en Android.
  ¿Dejarlos, o limitar a lo probado (escala, pantalla completa,
  audio, remapeo)?

## Sugerencias de poner (solo si Ivan quiere)

- Guardado de campaña persistente (el cartucho no tiene SRAM).
- Selector de etapa completada.
- Traducción ES en tiempo de ejecución.
- Caché de bloques del intérprete para rendimiento Android
  sin-código (la ruta principal ya es AOT con el sh).

## Estados trabados en cel — causa y arreglo (2026-12-22)

Reporte de Ivan: el botón de guardar estados se quedaba trabado y el
táctil también. Causas encontradas, dos:

1. «Guardado/Estados» cerraba nuestro menú y empujaba F11, abriendo el
   navegador modal del host. Su bucle (`PumpOverlayEvents`) solo
   escucha teclado y mando físico: no llama a `handle_event` del
   título, no sondea ni dibuja el overlay táctil y salir exige pad B o
   Escape/Backspace. En cel sin mando no había salida posible.
2. En pausa el host no llama `frame_begin`, así que `poll()` no corría
   y tocar la barra MENU no cerraba nuestro menú (solo las filas por
   evento).

Arreglo: submenú de estados propio dentro de la pausa (Guardar slot
1-4, Cargar slot 1-4 con VACIO/OCUPADO, Volver; estado de la acción
en pantalla), navegable por tacto, ratón, teclado y mando;
MENU/ESC/atrás siempre salen (ESC/atrás desde estados vuelve al menú).
`poll_pause` sondea el tacto mientras el menú está abierto. El gesto
táctil SEL+R ya no se entrega al host (abriría su modal); con mando
físico Select+R y F11 en escritorio siguen disponibles y salen con
B/Escape. Al cerrar/cargar, los dedos que confirmaron se ignoran
hasta soltar (sin dedos fantasma ni botones pulsados al volver).

Verificación: unit tests de filas de estados, gesto SEL+R y dedos
ignorados (TODO OK); smoke VM guardar slot 1 → cargar slot 1 →
seguir jugando hasta el frame 600, exit 0, con `save0.sav` +
miniatura creados; captura del submenú con slot ocupado/vacíos.
Pendiente: confirmación táctil en el teléfono de Ivan (APK v10).

Verificación del resto de menús en esta pasada (código): cada fila
de Juego/Controles/Pantalla/Audio/Guardado/FPS tiene acción real o
sale limpio; las que invocan al host por tecla sintética (launcher
Ctrl+L, pantalla completa, ventana ±, volumen ±) ya no se consumen
en el menú. Launcher: Browse/PLAY/Settings/Configure verificados en
pasadas anteriores; Mods oculto y Save oculto por decisión de Ivan.

## Sugerencias ordenadas (impacto/esfuerzo/riesgo, sin implementar)

1. **Autoguardado al salir / continuar donde ibas** — impacto alto,
   esfuerzo bajo (slot propio con el mismo mecanismo de estados),
   riesgo bajo. Lo más factible: el cartucho no tiene SRAM y hoy
   cerrar la app pierde la partida si no guardaste estado a mano.
2. **Confirmación antes de sobrescribir slot / cargar** — impacto
   medio, esfuerzo bajo, riesgo bajo. Evita perder un estado bueno
   con un toque.
3. **Más slots (8-12) con miniatura en el submenú** — impacto medio,
   esfuerzo medio (dibujo de miniaturas que ya se guardan), riesgo
   bajo. El host ya soporta 12 slots.
4. **Guardado de campaña** (etapa/tiempo persistentes sin estado
   completo) — impacto alto, esfuerzo medio-alto (hay que localizar
   variables del juego y validar), riesgo medio.
5. **Selector de etapa completada** — impacto medio, esfuerzo
   medio-alto (depende de lo anterior), riesgo medio.
6. **Traducción ES en tiempo de ejecución** — impacto medio,
   esfuerzo alto (tabla de textos/parcheo), riesgo medio.
7. **Caché de bloques del intérprete** — impacto solo en sin-código
   Android, esfuerzo alto (framework), riesgo alto. La ruta principal
   AOT con el sh ya rinde completo; lo menos factible ahora.

Recomendación: 1 + 2 en la siguiente pasada (baratas y seguras),
luego 3 si Ivan quiere más slots.

## Autoguardado + confirmación + pantalla completa (2026-12-22)

Ivan eligió las sugerencias 1 + 2 y añadió pantalla completa real en
Android; después aclaró que el botón de pantalla completa cambiaba
una vez y ya no volvía a la normalidad. Aplicado:

- **Autoguardado al salir**: archivo propio `autosave.sav` junto a los
  slots (nunca pisa los manuales 1-4 ni el quick del host; el
  `Autosave` de config.ini del framework usa el slot 0 y queda en 0).
  Guarda al salir por el menú, al cerrar la ventana, en
  SDL_EVENT_QUIT/TERMINATING y al pasar a segundo plano en Android
  (event watch WILL_ENTER_BACKGROUND, antes de que el sistema pueda
  matar el proceso). Al arrancar, si hay autoguardado, diálogo propio
  «HAY UN AUTOGUARDADO / SEGUIR DONDE IBAS» con CONTINUAR (defecto) o
  EMPEZAR DE NUEVO, táctil/teclado/mando. En Guardado: «AUTOGUARDADO
  AL SALIR: SI/NO» (persistente en touch.ini, defecto SI),
  «CONTINUAR AUTOGUARDADO» y «BORRAR AUTOGUARDADO», con estado en
  pantalla. No guarda si la partida no ha arrancado ni con la oferta
  de continuar sin resolver (no pisa el autoguardado viejo).
- **Confirmación de slots**: guardar sobre un slot ocupado y cargar
  un slot ocupado (se pierde lo actual) abren diálogo propio dentro
  de la pausa (SI, CONFIRMAR / CANCELAR, con CANCELAR por defecto),
  táctil/teclado/mando; ESC/atrás/Este/guía cancelan sin tocar nada.
  Guardar en vacío sigue directo; cargar vacío solo avisa.
- **Pantalla completa bidireccional**: la fila Pantalla muestra
  «PANTALLA COMPLETA: SI/NO» y alterna el estado solicitado
  persistido, aplicado en ambos sentidos: SDL fullscreen + immersive
  Java en Android (WindowInsetsController, barras transitorias al
  deslizar, notch shortEdges; flags clásicos en API 28-29), SDL
  fullscreen en PC. Antes era una tecla sintética Alt+Enter al host:
  entraba y el estado real (SDL/Android) se desincronizaba de la UI,
  sin vuelta. La preferencia vive en SharedPreferences (la aplica
  MainActivity en el launcher y al recuperar foco/resume, también
  tras el selector SAF) y en touch.ini; el nativo lee la de Java al
  arrancar para sincronizar la fila. Al salir de pantalla completa
  el viewport se recalcula por frame y el tacto deshace el encaje
  real, sin atasco. Landscape se mantiene siempre.

Verificación: unit tests (confirmación necesaria/filas/defecto,
autoguardado activo-en-marcha-sin-oferta, toggle entra/sale x6,
transformada táctil) TODO OK; smoke VM guardar vacío → sobrescribir
cancelar → sobrescribir confirmar → cargar cancelar → cargar
confirmar, exit 0; autoguardado al salir (autosave.sav creado) y
continuar al arrancar (carga OK); capturas del diálogo de
confirmación y de la oferta de continuar. Pendiente honesto:
immersive y toggle en el teléfono de Ivan (APK v11), sin emulador
aquí.

## 2026-12-22 (tarde): PC sin overlay, cursor, menú sin estirar, noche
- Overlay táctil y barras MENU/EDIT SOLO en Android; en PC no
  aparecen salvo BIGRUN_TOUCH=1 explícito (un enabled=1 viejo en
  touch.ini ya no los enciende). Menú pausa PC con ESC, sección
  Controles sin filas táctiles (solo remapeo).
- Cursor PC siempre visible (el host lo oculta con la ventana
  enfocada; el título lo muestra en attach/frame/pausa).
- Menú sin estiramiento: en PC va en el frame 256x224 fiel; en
  frame ancho (Android) se comprime x 6/7 contra el PAR 7/6 y los
  clics deshacen la misma transformada.
- Pseudo-hi-res ($2133 bit 3): el juego lo usa en carrera nocturna
  y mapa para transparencia por columnas 512 main/sub. Faltaba el
  hook draw_hires_frame, así que el host no enlazaba la superficie
  sub y los laterales se veían sólidos oscuros con el óvalo de
  faros recortado. Ahora se promedian main+sub por columna.
- Windows cross en Mint limpio: faltaba zlib MinGW
  (find_package(ZLIB) de recomp-persistence-core). El script
  instala libz-mingw-w64-dev por apt o, si apt no puede, compila
  zlib 1.3.1 estático fijado por SHA-256 en .deps/ y pasa
  ZLIB_INCLUDE_DIR/ZLIB_LIBRARY. Si zlib viene del sistema,
  zlib1.dll viaja junto al .exe en el ZIP.
