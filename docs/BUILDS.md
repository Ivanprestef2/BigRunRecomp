# Builds para Ivan (Linux Mint): Linux, Windows y Android

El paquete fuente **no contiene la ROM ni código generado**.

**Ruta principal recomendada, como VRally3Recomp: fuente +
`./COMPILAR-TODO.sh todo` con tu copia.** Cada quien compila en su
máquina y obtiene Linux, Windows y Android AOT con rendimiento
completo, sin perder velocidad frente a un emulador. Las variantes
sin-código y setup quedan como opciones secundarias documentadas
para repartir; no son la ruta principal.

Las distribuciones:

- **Con código generado (AOT, la rápida)**: cada quien compila desde su
  copia legal (`todo|linux|windows|android`). Los ZIP de `dist/` no
  llevan ROM, `src/gen`, saves ni claves, **pero el binario sí lleva
  compilado dentro el código generado desde tu copia**, así que esos
  ZIP no se reparten: son para tu máquina.
- **Sin código del juego (interpreter-only, la repartible)**:
  `./COMPILAR-TODO.sh dist` compila Linux + Windows + Android **sin ROM
  y sin generar código**: tablas de despacho vacías y todo el código
  guest en el tier intérprete (LLE). Los ZIP `*-sin-codigo.zip` no
  contienen nada del juego y se pueden repartir tal cual; al abrirlos,
  el launcher pide la copia legal a cada jugador y la verifica.

- **Setup PC (compila al escoger la ROM)**: `./COMPILAR-TODO.sh setup`
  genera ZIPs Linux/Windows con el binario intérprete + el árbol fuente
  sin `src/gen`. Al abrirlo y escoger su ROM, cada jugador puede pulsar
  **Generate & rebuild** en el launcher y compilar el AOT en su propio
  PC (cmake + compilador C + python3, o el pack de herramientas que el
  host descarga), sin depender de Linux y sin que nada generado se
  reparta. También puede jugar ya en intérprete sin compilar nada.

**Cuál usar: la principal es AOT con el sh** (`todo` desde tu copia,
o `android` solo para tu teléfono) para jugar con rendimiento
completo. Secundarias: **sin-código para repartir** (`dist`) y
**setup para repartir en PC con compilación local al escoger la ROM**.

Rendimiento medido en esta VM (Xvfb, render por software, overlay
táctil activo, ruta de conducción de 12.060 frames): intérprete
186,8 s antes de apagar el rewind por defecto → 153,0 s después
(64,6 → 78,8 fps de pared, ~18 % más rápido); AOT 150,2 s
(80,3 fps, 526.197 despachos nativos), 0 misses en ambas. En el
teléfono de Ivan la variante sin código iba lenta; la AOT con
rewind apagado es la recomendada para jugar. La medida final es
su hardware.

## Pasos

1. Descomprime el paquete fuente en una ruta corta, p. ej. `~/BigRunRecomp`.
2. Pon tu copia del juego junto a `COMPILAR-TODO.sh` con el nombre
   **`bigrun.sfc`** (o pasa su ruta como segundo argumento).
   Debe ser la revisión objetivo: SHA-256
   `44e1b0434c9ceed6d94f26518955597a3ad91d02d8f4270795360eb80a7f0023`.
3. Ejecuta:

   ```sh
   ./COMPILAR-TODO.sh            # menú
   ./COMPILAR-TODO.sh todo       # Linux + Windows + Android
   ./COMPILAR-TODO.sh linux      # solo una
   ./COMPILAR-TODO.sh windows /ruta/a/tu/copia.sfc
   ./COMPILAR-TODO.sh dist       # ZIPs repartibles sin código, sin ROM
   ./COMPILAR-TODO.sh setup      # ZIPs PC: compila AOT al escoger la ROM
   ```

4. El script verifica el SHA-256, instala con `apt` lo que falte (solo si
   falta), instala Rust en tu usuario si no está, descarga las dependencias
   fijadas (SNESRecomp y recomp-ui en los commits de `framework_pins.txt`),
   genera el código desde tu copia y compila. Todo queda en `compilar.log`
   y al final muestra un resumen con una línea OK/FALLO por plataforma
   pedida (también si algo falla, con código de salida distinto de
   cero); no se cierra sin enseñarlo.
5. Resultados en `dist/`:
   - `BigRunRecomp-<versión>-linux-x64.zip`
   - `BigRunRecomp-<versión>-windows-x64.zip`
   - `BigRunRecomp-<versión>-android-arm64.zip` (APK dentro).
   - Con `dist`: los mismos tres con sufijo `-sin-codigo`, repartibles.

Al abrir el juego, el launcher te pedirá tu copia y la verificará.
Controles: **Arriba = marcha baja, Abajo = marcha alta, A = acelerar,
B = frenar, Izquierda/Derecha = dirigir**. Para salir de la línea de
salida: Arriba (marcha baja) y luego A mantenido.

## Qué hace cada ruta

- **Linux nativo**: CMake + Ninja, Release, perfil del framework
  `release` (-O3; antes caía en `quick`/-O1), SDL3 estático desde
  fuente fijada, `-DSDL_X11_XTEST=OFF`. Windows y Android también
  compilan con `SNESRECOMP_BUILD_PROFILE=release`.
- **Windows cross**: MinGW-w64 (`gcc-mingw-w64-x86-64`) con
  `scripts/mingw-toolchain.cmake`; SDL3 estático y runtime estático, sin
  DLLs sueltas. El `.exe` resultante se prueba en un PC Windows real.
- **Android (APK)**: proyecto Gradle propio en `android/` (arm64-v8a,
  minSdk 28, compileSdk/targetSdk 35, AGP 8.7.3, Gradle 8.9, NDK
  27.1.12297006, CMake SDK 3.31.1, actividad SDL3). El script instala
  JDK 17 + SDK/NDK si faltan (`scripts/install-android-tools.sh`, con
  respaldo de descarga directa si sdkmanager no atraviesa el proxy),
  genera el código desde tu copia, compila con Gradle
  (`scripts/build-android.sh`) y deja
  `dist/BigRunRecomp-<versión>-android-arm64.zip` con el APK dentro.
  Firma debug generada localmente (instalable para pruebas; para
  publicar, tu propio keystore fuera del repo). La ROM no va en el
  APK: al abrir la app, el launcher te pedirá tu copia. Overlay
  táctil movible y monitor FPS activos por defecto en Android.
  Verificado aquí: APK generado, `aapt2`/`apksigner` OK, solo
  `lib/arm64-v8a/libmain.so` (SDL estático dentro) y sin ROM/saves/
  claves. Pendiente: probarlo en teléfono real.

## Controles táctiles Android

Overlay táctil movible propio (`src/touch_overlay.c`): cruceta, A/B/X/Y,
L/R, Select/Start, multitáctil, modo EDIT para arrastrar botones con
tamaño/opacidad ajustables y diseño guardado en `touch.ini`; activo en
Android y con `BIGRUN_TOUCH=1` en escritorio. Menú de pausa por secciones (ESC/MENU) con controles, pantalla,
audio, guardado y FPS. Monitor FPS pequeño
(F10 lo alterna). Verificado con captura en escritorio/Xvfb; falta
probarlo en teléfono real cuando haya APK. Detalle en
`docs/ANDROID_TACTIL.md`.

## Código generado y promoción

`tools/regen.sh` genera `src/gen/` localmente desde tu copia. La receta
`recomp/generate.toml` incluye el perfil de cobertura de la Fase 1
(`recomp/profiles/`, solo direcciones y hashes, sin datos de la ROM), así
que tu build obtiene también las funciones promovidas a código nativo
AOT de la iteración 1, con el resto cubierto por el intérprete.

## Lista completa de añadidos de esta entrega

- `COMPILAR-TODO.sh`: menú/argumentos todo|linux|windows|android,
  detección de `./bigrun.sfc` o ruta argumento, verificación SHA-256,
  instalación apt solo de lo que falta, Rust vía rustup si falta,
  descarga fijada de submódulos, generación desde tu copia, compilación
  Linux/Windows, intento Android con NDK y aviso honesto si falta,
  ZIPs en `dist/` con guardia anti-ROM/gen/saves/claves, `compilar.log`
  y resumen final con pausa si hay terminal.
- `scripts/mingw-toolchain.cmake`: toolchain cross Windows x86-64.
- `recomp/profiles/fase1-cobertura.json(.jsonl)` + entrada `profiles`
  en `recomp/generate.toml`: promoción AOT reproducible en tu máquina.
- `docs/BUILDS.md` (este archivo), `docs/ANDROID_TACTIL.md` (estado
  honesto del overlay táctil y mapeo de botones) y README actualizado.
- `src/touch_overlay.c/.h` + hooks en `src/main.c`/`src/game_rtl.c`:
  overlay táctil movible multitáctil y monitor FPS.
- `.gitignore`: `compilar.log`, `dist/`, builds por plataforma y
  `bigrun.sfc` fuera del repo.
