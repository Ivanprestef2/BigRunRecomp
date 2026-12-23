#!/usr/bin/env bash
# ============================================================
#  BigRunRecomp - Compilar Linux / Windows / Android
#  Pon tu copia legal del juego como ./bigrun.sfc (o pasa su
#  ruta como segundo argumento) y ejecuta:
#  RUTA PRINCIPAL RECOMENDADA (como VRally3Recomp): fuente + este
#  script con tu copia, AOT y rendimiento completo en las tres.
#      ./COMPILAR-TODO.sh            (menú; opción 1 por defecto)
#      ./COMPILAR-TODO.sh todo       (RECOMENDADO: las tres AOT)
#      ./COMPILAR-TODO.sh linux|windows|android [ruta-rom]
#      ./COMPILAR-TODO.sh dist   (secundario, SIN código del juego, sin ROM:
#        ZIPs repartibles Linux+Windows+Android interpreter-only;
#        el launcher pide la copia legal a cada jugador)
#      ./COMPILAR-TODO.sh setup  (secundario, PC Linux+Windows, sin ROM: binario
#        intérprete + árbol fuente en el mismo ZIP. Al escoger su ROM,
#        cada jugador puede compilar AOT en su propio PC desde el
#        launcher -Generate & rebuild- para rendimiento completo,
#        sin depender de Linux ni repartir código generado)
#  Los ZIP resultantes quedan en dist/ SIN la ROM y sin claves.
#  Ojo: los ZIP normales llevan el código generado compilado en
#  el binario; los *-sin-codigo.zip de `dist` no llevan nada del
#  juego. Todo queda registrado en compilar.log
# ============================================================
set -u
cd "$(dirname "$0")" || exit 1
ROOT="$PWD"
EXPECTED_SHA256="44e1b0434c9ceed6d94f26518955597a3ad91d02d8f4270795360eb80a7f0023"
VERSION="$(tr -d '[:space:]' < VERSION 2>/dev/null || echo 0.1.0)"
JOBS="$(nproc 2>/dev/null || echo 4)"

# Registro completo sin perder la salida en pantalla.
exec > >(tee -a "$ROOT/compilar.log") 2>&1
echo "============================================================"
echo " BigRunRecomp $VERSION - $(date '+%Y-%m-%d %H:%M:%S')"
echo " Proyecto: $ROOT"
echo "============================================================"

# ---------- timestamps futuros (bucle de reconfiguracion) ----------
# El ZIP de fuentes puede guardar horas de otra zona horaria; al
# extraerlo, los fuentes quedan fechados EN EL FUTURO respecto al
# reloj local. Ninja ve entonces las entradas siempre mas nuevas
# que build.ninja y reconfigura CMake en bucle infinito
# ("Re-running CMake" sin compilar nunca). Defensa: cualquier
# archivo del arbol fechado en el futuro se retrasa a hace 2 min.
# No se toca la ROM del usuario ni los directorios de build.
normalize_future_timestamps() {
  local limit=$(( $(date +%s) - 120 )) count
  count=$(find . -path ./.git -prune -o -path './build-*' -prune -o \
      -path ./dist -prune -o -path './android/app/build' -prune -o \
      -path './android/app/.cxx' -prune -o -type f \
      ! -iname '*.sfc' ! -iname '*.smc' -newermt "@$((limit + 120))" \
      -print 2>/dev/null | wc -l)
  if [ "$count" -gt 0 ]; then
    echo " [OK] $count archivos con fecha futura (extraccion del ZIP):"
    echo "      normalizando timestamps para evitar el bucle de CMake."
    find . -path ./.git -prune -o -path './build-*' -prune -o \
      -path ./dist -prune -o -path './android/app/build' -prune -o \
      -path './android/app/.cxx' -prune -o -type f \
      ! -iname '*.sfc' ! -iname '*.smc' -newermt "@$((limit + 120))" \
      -exec touch -d "@$limit" {} + 2>/dev/null || true
  fi
}
normalize_future_timestamps

RESULTS=()
note() { RESULTS+=("$1"); echo ">> $1"; }

pause_if_tty() {
  if [ -t 0 ]; then
    echo
    read -r -p "Pulsa Enter para cerrar..." _ || true
  fi
}
finish() {
  echo
  echo "==================== RESUMEN ===================="
  for r in "${RESULTS[@]:-}"; do [ -n "$r" ] && echo " - $r"; done
  echo " ZIPs en: $ROOT/dist/   Registro: $ROOT/compilar.log"
  echo " RUTA PRINCIPAL: AOT con este script (todo/android, desde tu copia,"
  echo "  rendimiento completo). Secundarias: dist (repartir) y setup (PC)."
  echo " Para REPARTIR: ZIPs *-sin-codigo.zip (dist, sin código del juego)."
  echo " Para PC sin depender de Linux: ZIPs *-setup.zip (setup): cada"
  echo "  jugador compila AOT en su PC al escoger su ROM (launcher)."
  echo "================================================="
  pause_if_tty
  exit "${1:-0}"
}

# ---------- qué compilar ----------
TARGET="${1:-}"
ROM_ARG="${2:-}"
if [ -z "$TARGET" ]; then
  if [ -t 0 ]; then
    echo " ¿Qué quieres compilar?"
    echo "   [1] TODAS AOT (Linux + Windows + Android) - RUTA PRINCIPAL RECOMENDADA: rendimiento completo, desde tu copia"
    echo "   [2] Solo Linux AOT"
    echo "   [3] Solo Windows AOT (cross MinGW)"
    echo "   [4] Solo Android AOT (APK rápido para tu teléfono, desde tu copia)"
    echo "   [5] DIST sin código del juego (secundario: repartible, sin ROM; más lento: intérprete)"
    echo "   [6] SETUP PC (secundario, Linux+Windows: al escoger la ROM, compila AOT en tu PC)"
    echo "   [0] Salir"
    read -r -p "Elige una opción [1]: " opt || opt=1
    case "${opt:-1}" in
      1) TARGET=todo ;; 2) TARGET=linux ;; 3) TARGET=windows ;;
      4) TARGET=android ;; 5) TARGET=dist ;; 6) TARGET=setup ;; 0) note "Cancelado por el usuario"; finish 0 ;;
      *) TARGET=todo ;;
    esac
  else
    TARGET=todo
  fi
fi
case "$TARGET" in
  todo|linux|windows|android|dist|setup) ;;
  *) echo "Uso: $0 [todo|linux|windows|android|dist|setup] [ruta-a-tu-copia.sfc]"; finish 2 ;;
esac

# ---------- localizar y verificar la copia ----------
# En modo dist NO hace falta ROM: no se genera código del juego.
if [ "$TARGET" = dist ] || [ "$TARGET" = setup ]; then
  echo " Modo $TARGET: sin código del juego; no se necesita ROM ni Rust."
fi
ROM=""
for cand in "$ROM_ARG" "./bigrun.sfc" "./BigRun.sfc" ./*.sfc ./*.smc; do
  [ -n "$cand" ] && [ -f "$cand" ] && { ROM="$cand"; break; }
done
if [ -z "$ROM" ] && [ "$TARGET" != dist ] && [ "$TARGET" != setup ]; then
  echo "[ERROR] No encontré tu copia del juego."
  echo "        Ponla junto a este script con el nombre bigrun.sfc"
  echo "        o pásala así: ./COMPILAR-TODO.sh $TARGET /ruta/a/tu/copia.sfc"
  note "SIN ROM: no se compiló nada"
  finish 1
fi
if [ -n "$ROM" ]; then
ROM="$(cd "$(dirname "$ROM")" && pwd)/$(basename "$ROM")"
ACTUAL_SHA256="$(sha256sum "$ROM" | awk '{print $1}')"
echo " Copia: $ROM"
if [ "$ACTUAL_SHA256" != "$EXPECTED_SHA256" ]; then
  echo "[ERROR] SHA-256 no coincide."
  echo "        Esperado: $EXPECTED_SHA256"
  echo "        Tu copia: $ACTUAL_SHA256"
  echo "        Debe ser la revisión japonesa objetivo (LoROM 1 MiB, BIG RUN)."
  note "ROM RECHAZADA: SHA-256 distinto"
  finish 1
fi
echo " [OK] SHA-256 correcto: revisión objetivo verificada."
fi

# ---------- herramientas ----------
need_apt=()
check_cmd() { command -v "$1" >/dev/null 2>&1 || need_apt+=("$2"); }
check_cmd gcc build-essential
check_cmd g++ build-essential
check_cmd cmake cmake
check_cmd ninja ninja-build
check_cmd python3 python3
check_cmd git git
check_cmd zip zip
check_cmd pkg-config pkg-config
check_cmd curl curl
if [ "$TARGET" = todo ] || [ "$TARGET" = windows ] || [ "$TARGET" = dist ] || [ "$TARGET" = setup ]; then
  check_cmd x86_64-w64-mingw32-gcc gcc-mingw-w64-x86-64
  check_cmd x86_64-w64-mingw32-g++ g++-mingw-w64-x86-64
fi
if [ "$TARGET" = todo ] || [ "$TARGET" = android ] || [ "$TARGET" = dist ]; then
  check_cmd java openjdk-17-jdk
fi
# Cabeceras de desarrollo para SDL3 (Linux nativo)
if [ "$TARGET" = todo ] || [ "$TARGET" = linux ] || [ "$TARGET" = dist ] || [ "$TARGET" = setup ]; then
  [ -f /usr/include/GL/gl.h ] || need_apt+=(libgl1-mesa-dev)
  [ -f /usr/include/X11/Xlib.h ] || need_apt+=(libx11-dev libxext-dev libxcursor-dev libxi-dev libxrandr-dev libxss-dev libxtst-dev libxfixes-dev libdbus-1-dev)
fi
if [ "${#need_apt[@]}" -gt 0 ]; then
  # únicos
  mapfile -t need_apt < <(printf '%s\n' "${need_apt[@]}" | sort -u)
  echo " Instalando herramientas que faltan: ${need_apt[*]}"
  if command -v apt-get >/dev/null 2>&1; then
    sudo apt-get update && sudo apt-get install -y "${need_apt[@]}" || {
      echo "[ERROR] apt falló; instala a mano: ${need_apt[*]}"
      note "FALLO instalando herramientas (${need_apt[*]})"
      finish 1
    }
  else
    echo "[ERROR] No hay apt-get. Instala a mano: ${need_apt[*]}"
    note "FALLO: sin apt-get"
    finish 1
  fi
else
  echo " [OK] Herramientas presentes; no se toca apt."
fi

# Rust (el analizador/recompilador lo necesita para generar código)
export PATH="$HOME/.cargo/bin:$PATH"
if [ "$TARGET" != dist ] && [ "$TARGET" != setup ] && ! command -v cargo >/dev/null 2>&1; then
  echo " Instalando Rust (usuario local, vía rustup)..."
  curl --proto '=https' --tlsv1.2 -sSf https://sh.rustup.rs | sh -s -- -y --profile minimal || {
    echo "[ERROR] No se pudo instalar Rust."
    note "FALLO instalando Rust"
    finish 1
  }
  export PATH="$HOME/.cargo/bin:$PATH"
fi
[ "$TARGET" != dist ] && [ "$TARGET" != setup ] && echo " [OK] cargo: $(cargo --version 2>/dev/null)"

# ---------- dependencias fijadas (submódulos) ----------
fetch_pinned() { # dir url commit
  if [ -f "$1/CMakeLists.txt" ] || [ -f "$1/runner/runner.cmake" ] || [ -f "$1/recomp_ui.cmake" ]; then
    echo " [OK] $1 ya presente."
    return 0
  fi
  echo " Descargando $1 @ $3 ..."
  rm -rf "$1.tmp"
  git clone --quiet "$2" "$1.tmp" && git -C "$1.tmp" checkout --quiet "$3" || return 1
  rm -rf "$1.tmp/.git"
  rm -rf "$1"; mv "$1.tmp" "$1"
}
if [ -d .git ]; then
  git submodule update --init --recursive || echo "[AVISO] git submodule falló; pruebo descarga fijada."
fi
fetch_pinned snesrecomp https://github.com/RetroPortingToolKit/snesrecomp 72c9356ddf49f457eaab6ec1bfa8cfc4be9e16fb || { note "FALLO descargando snesrecomp"; finish 1; }
fetch_pinned recomp-ui https://github.com/mstan/recomp-ui.git 78206efd99cda2f9e1345377c4e5421dfdc61906 || { note "FALLO descargando recomp-ui"; finish 1; }
# Parche de título: oculta el botón Mods del launcher (sin mods en este
# juego; loader intacto). Idempotente; también lo aplica build-android.sh.
PATCH="patches/recomp-ui-hide-mods-ui.patch"
if [ -f "$PATCH" ]; then
  if git -C recomp-ui apply --reverse --check "../$PATCH" >/dev/null 2>&1; then
    echo " [OK] Parche ocultar Mods ya aplicado."
  elif git -C recomp-ui apply --check "../$PATCH" >/dev/null 2>&1; then
    git -C recomp-ui apply "../$PATCH" || { note "FALLO aplicando $PATCH"; finish 1; }
    echo " [OK] Parche ocultar Mods aplicado."
  else
    note "FALLO: $PATCH no aplica limpio sobre recomp-ui fijado"; finish 1
  fi
fi

# Parches snesrecomp de titulo: replay espera VBlank + SPC700 rapido
# (medidos, WAV identico; kill-switches SNESRECOMP_NO_RDNMI_FF=1).
# Migracion: resume-audio paso de Android-only a Android+PC;
# arboles con la version anterior necesitan quitar los guards.
python3 tools/migrate_resume_patch.py 2>/dev/null || true
for PATCH in patches/snesrecomp-rdnmi-wait-replay.patch \
             patches/snesrecomp-spc700-port-classify-ram-fastpath.patch \
             patches/snesrecomp-android-vsync0-timer-pacing.patch \
             patches/snesrecomp-android-resume-audio-clock.patch \
             patches/snesrecomp-android-decouple-present-audio.patch \
             patches/snesrecomp-audio-preserve-sfx-backlog.patch; do
  [ -f "$PATCH" ] || continue
  if { [ "$PATCH" = patches/snesrecomp-android-resume-audio-clock.patch ] || \
       [ "$PATCH" = patches/snesrecomp-android-decouple-present-audio.patch ]; } && \
     git -C snesrecomp apply --reverse --check ../patches/snesrecomp-audio-preserve-sfx-backlog.patch >/dev/null 2>&1; then
    echo " [OK] Parche $PATCH ya aplicado (bajo preserve-sfx)."
  elif [ "$PATCH" = patches/snesrecomp-android-resume-audio-clock.patch ] && \
     git -C snesrecomp apply --reverse --check ../patches/snesrecomp-android-decouple-present-audio.patch >/dev/null 2>&1; then
    echo " [OK] Parche $PATCH ya aplicado (bajo desacople)."
  elif git -C snesrecomp apply --reverse --check "../$PATCH" >/dev/null 2>&1; then
    echo " [OK] Parche $PATCH ya aplicado."
  elif git -C snesrecomp apply --check "../$PATCH" >/dev/null 2>&1; then
    git -C snesrecomp apply "../$PATCH" || { note "FALLO aplicando $PATCH"; finish 1; }
    echo " [OK] Parche $PATCH aplicado."
  else
    note "FALLO: $PATCH no aplica limpio sobre snesrecomp fijado"; finish 1
  fi
done

# ---------- generar código desde TU copia ----------
if [ "$TARGET" = dist ] || [ "$TARGET" = setup ]; then
  note "Sin código del juego: interpreter-only, el launcher pedirá la ROM"
else
  echo " Generando código recompilado desde tu copia (src/gen, solo local)..."
  if bash tools/regen.sh --rom "$ROM"; then
    note "Código generado desde tu copia: OK"
  else
    note "FALLO generando código (revisa compilar.log)"
    finish 1
  fi
fi

mkdir -p dist
package_zip() { # nombre-zip dir-stage
  local zip="dist/$1" stage="$2"
  rm -f "$zip"
  # Guardia: nada de ROM, código generado, saves ni claves en el ZIP.
  if find "$stage" \( -iname '*.sfc' -o -iname '*.smc' -o -iname '*.srm' \
       -o -iname '*.keystore' -o -iname '*.jks' -o -path '*/src/gen/*' \
       -o -name 'rom.cfg' \) | grep -q .; then
    echo "[ERROR] El stage $stage contiene archivos prohibidos; no empaqueto."
    return 1
  fi
  # Timestamps fijos en el pasado: un ZIP creado en otra zona
  # horaria dejaria los fuentes en el futuro al extraer y CMake/
  # Ninja reconfiguraria en bucle (ver normalize_future_timestamps).
  find "$stage" -exec touch -d "@946684800" {} + 2>/dev/null || true
  (cd "$stage" && zip -qrX "$ROOT/$zip" .)
  echo " [OK] $zip  SHA-256: $(sha256sum "$zip" | awk '{print $1}')"
}

stage_common() { # dir-stage
  mkdir -p "$1"
  [ -d mods ] && cp -r mods "$1/" 2>/dev/null || true
  cat > "$1/LEEME.txt" <<EOF
BigRunRecomp $VERSION
Al abrir el juego, el launcher te pedirá tu copia legal de
Jaleco Rally Big Run (Super Famicom, Japón). SHA-256 esperado:
$EXPECTED_SHA256
La ROM no viene incluida: es tu copia, en tu máquina.
Controles: Arriba = marcha baja, Abajo = marcha alta,
A = acelerar, B = frenar, Izquierda/Derecha = dirigir.
EOF
}

build_linux() { # $1 = "" (AOT) | sin-codigo (interpreter-only, repartible)
  local suffix="" bdir="build-linux" extra=""
  if [ "${1:-}" = sin-codigo ]; then
    suffix="-sin-codigo"; bdir="build-linux-dist"; extra="-DBIGRUN_INTERPRETER_ONLY=ON"
  fi
  echo "------------ Linux nativo$suffix ------------"
  cmake -S . -B "$bdir" -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DSNESRECOMP_BUILD_PROFILE=release -DSDL_X11_XTEST=OFF $extra || return 1
  cmake --build "$bdir" -j"$JOBS" || return 1
  [ -s "$bdir/BigRunSNESRecomp" ] || { echo "[ERROR] binario Linux no generado"; return 1; }
  local stage="dist/stage-linux$suffix"
  rm -rf "$stage"; stage_common "$stage"
  cp "$bdir/BigRunSNESRecomp" "$stage/"
  [ -d "$bdir/assets" ] && cp -r "$bdir/assets" "$stage/" || true
  [ -d "$bdir/mods" ] && cp -r "$bdir/mods" "$stage/" || true
  package_zip "BigRunRecomp-$VERSION-linux-x64$suffix.zip" "$stage" || return 1
  note "Linux$suffix: OK -> dist/BigRunRecomp-$VERSION-linux-x64$suffix.zip"
}


# ---------- zlib para MinGW (Windows cross) ----------
# recomp-persistence-core hace find_package(ZLIB REQUIRED). En un
# Mint/Ubuntu limpio el compilador MinGW NO trae zlib: sin esto el
# configure de Windows muere con "Could NOT find ZLIB". Orden:
#  1) si ya esta en el sysroot MinGW, nada que hacer;
#  2) paquete apt libz-mingw-w64-dev (universe en Ubuntu/Mint);
#  3) si apt no lo tiene o falla, zlib 1.3.1 fijado por SHA-256,
#     compilado estatico para MinGW en .deps/ (sin DLL que repartir)
#     y pasado a CMake con ZLIB_INCLUDE_DIR/ZLIB_LIBRARY explicitos
#     (el toolchain limita la busqueda al sysroot, ZLIB_ROOT no basta
#     y un cache viejo con NOTFOUND queda asi corregido).
ZLIB_CMAKE_ARGS=()
mingw_zlib_present() {
  [ -f /usr/x86_64-w64-mingw32/include/zlib.h ] && \
  { [ -f /usr/x86_64-w64-mingw32/lib/libz.dll.a ] || \
    [ -f /usr/x86_64-w64-mingw32/lib/libz.a ]; }
}
ensure_mingw_zlib() {
  ZLIB_CMAKE_ARGS=()
  if mingw_zlib_present; then
    echo " [OK] zlib MinGW presente en el sysroot."
    return 0
  fi
  local prefix="$ROOT/.deps/mingw-zlib"
  if [ -f "$prefix/include/zlib.h" ] && [ -f "$prefix/lib/libz.a" ]; then
    echo " [OK] zlib MinGW local ya compilado en .deps/mingw-zlib."
    ZLIB_CMAKE_ARGS=(-DZLIB_INCLUDE_DIR="$prefix/include"
                     -DZLIB_LIBRARY="$prefix/lib/libz.a")
    return 0
  fi
  echo " Falta zlib para MinGW; probando paquete libz-mingw-w64-dev..."
  if command -v apt-get >/dev/null 2>&1; then
    sudo apt-get update && sudo apt-get install -y libz-mingw-w64-dev || \
      echo " [AVISO] apt no pudo instalar libz-mingw-w64-dev; uso zlib local."
  fi
  if mingw_zlib_present; then
    echo " [OK] zlib MinGW instalado via apt."
    return 0
  fi
  echo " Compilando zlib 1.3.1 estatico para MinGW (fijado por SHA-256)..."
  local ver="1.3.1" sha="9a93b2b7dfdac77ceba5a558a580e74667dd6fede4585b91eefb60f03b72df23"
  local dl="$ROOT/.deps/downloads"
  local tarball="$dl/zlib-$ver.tar.gz"
  mkdir -p "$dl"
  if [ ! -f "$tarball" ] || \
     [ "$(sha256sum "$tarball" | awk '{print $1}')" != "$sha" ]; then
    curl -fsSL -o "$tarball" \
      "https://github.com/madler/zlib/releases/download/v$ver/zlib-$ver.tar.gz" || \
    curl -fsSL -o "$tarball" "https://www.zlib.net/fossils/zlib-$ver.tar.gz" || {
      echo "[ERROR] no se pudo descargar zlib $ver"; return 1; }
  fi
  if [ "$(sha256sum "$tarball" | awk '{print $1}')" != "$sha" ]; then
    echo "[ERROR] SHA-256 de zlib-$ver.tar.gz no coincide; no lo uso."
    return 1
  fi
  rm -rf "$ROOT/.deps/zlib-$ver" "$ROOT/.deps/build-zlib-mingw"
  tar -xzf "$tarball" -C "$ROOT/.deps" || return 1
  cmake -S "$ROOT/.deps/zlib-$ver" -B "$ROOT/.deps/build-zlib-mingw" \
        -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF \
        -DCMAKE_INSTALL_PREFIX="$prefix" \
        -DCMAKE_TOOLCHAIN_FILE="$ROOT/scripts/mingw-toolchain.cmake" || return 1
  cmake --build "$ROOT/.deps/build-zlib-mingw" -j"$JOBS" || return 1
  cmake --install "$ROOT/.deps/build-zlib-mingw" >/dev/null || return 1
  # El CMake de zlib en Windows instala libzlibstatic.a, no libz.a.
  [ -f "$prefix/lib/libzlibstatic.a" ] && \
    cp "$prefix/lib/libzlibstatic.a" "$prefix/lib/libz.a"
  [ -f "$prefix/lib/libz.a" ] || { echo "[ERROR] zlib local no generado"; return 1; }
  echo " [OK] zlib MinGW local listo (estatico, sin DLL)."
  ZLIB_CMAKE_ARGS=(-DZLIB_INCLUDE_DIR="$prefix/include"
                   -DZLIB_LIBRARY="$prefix/lib/libz.a")
}

build_windows() { # $1 = "" (AOT) | sin-codigo
  local suffix="" bdir="build-windows" extra=""
  if [ "${1:-}" = sin-codigo ]; then
    suffix="-sin-codigo"; bdir="build-windows-dist"; extra="-DBIGRUN_INTERPRETER_ONLY=ON"
  fi
  echo "------------ Windows cross (MinGW)$suffix ------------"
  ensure_mingw_zlib || return 1
  cmake -S . -B "$bdir" -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DSNESRECOMP_BUILD_PROFILE=release $extra \
        "${ZLIB_CMAKE_ARGS[@]}" \
        -DCMAKE_TOOLCHAIN_FILE=scripts/mingw-toolchain.cmake || return 1
  cmake --build "$bdir" -j"$JOBS" || return 1
  [ -s "$bdir/BigRunSNESRecomp.exe" ] || { echo "[ERROR] .exe no generado"; return 1; }
  local stage="dist/stage-windows$suffix"
  rm -rf "$stage"; stage_common "$stage"
  cp "$bdir/BigRunSNESRecomp.exe" "$stage/"
  # Si zlib vino del paquete del sistema (libz.dll.a), el .exe puede
  # pedir zlib1.dll en Windows: va junto al .exe. Con el zlib local
  # estatico no hay DLL y esto no copia nada.
  for dll in /usr/x86_64-w64-mingw32/bin/zlib1.dll \
             /usr/x86_64-w64-mingw32/lib/zlib1.dll; do
    [ -f "$dll" ] && cp "$dll" "$stage/" && break
  done
  [ -d "$bdir/assets" ] && cp -r "$bdir/assets" "$stage/" || true
  [ -d "$bdir/mods" ] && cp -r "$bdir/mods" "$stage/" || true
  package_zip "BigRunRecomp-$VERSION-windows-x64$suffix.zip" "$stage" || return 1
  note "Windows$suffix: OK -> dist/BigRunRecomp-$VERSION-windows-x64$suffix.zip"
}

build_android() { # $1 = "" (AOT) | sin-codigo
  local suffix=""
  [ "${1:-}" = sin-codigo ] && suffix="-sin-codigo"
  echo "------------ Android (APK arm64)$suffix ------------"
  # Instala JDK17/SDK/NDK si faltan y compila el APK con Gradle.
  # La ROM no va en el APK; en sin-codigo tampoco va código generado.
  if [ -n "$suffix" ]; then
    BIGRUN_INTERPRETER_ONLY=ON bash scripts/build-android.sh || return 1
  else
    bash scripts/build-android.sh || return 1
  fi
  local apk
  apk="$(ls -t android/app/build/outputs/apk/release/*.apk 2>/dev/null | head -n1)"
  if [ -z "$apk" ] || [ ! -s "$apk" ]; then
    echo "[ERROR] APK no encontrado tras Gradle."
    return 1
  fi
  local stage="dist/stage-android$suffix"
  rm -rf "$stage"; stage_common "$stage"
  cp "$apk" "$stage/BigRunRecomp-$VERSION$suffix.apk"
  package_zip "BigRunRecomp-$VERSION-android-arm64$suffix.zip" "$stage" || return 1
  note "Android$suffix: APK OK -> dist/BigRunRecomp-$VERSION-android-arm64$suffix.zip"
}

build_setup() { # $1 = linux|windows ; binario intérprete + fuente
  local plat="$1" exe="BigRunSNESRecomp" bdir="build-linux-dist"
  [ "$plat" = windows ] && { exe="BigRunSNESRecomp.exe"; bdir="build-windows-dist"; }
  echo "------------ Setup $plat (compila AOT en el PC del jugador) ------------"
  if [ "$plat" = linux ]; then build_linux sin-codigo || return 1
  else build_windows sin-codigo || return 1; fi
  local zip="dist/BigRunRecomp-$VERSION-$plat-setup.zip"
  rm -f "$zip"
  # Árbol fuente SIN código generado/ROM/builds + binario en la raíz:
  # el launcher encuentra snesrecomp/snesrecomp_cli.py y recomp/bank00.cfg
  # junto al ejecutable y ofrece Generate & rebuild con la ROM del jugador.
  EXE_SRC="$bdir/$exe" EXE_NAME="$exe" ZIP_OUT="$zip" VERSION="$VERSION" \
  EXPECTED_SHA256="$EXPECTED_SHA256" python3 - <<'PYEOF'
import os, zipfile
root = os.getcwd()
exe_src, exe_name = os.environ["EXE_SRC"], os.environ["EXE_NAME"]
skip_dirs = {".git", "dist", "captures", "__pycache__", ".gradle", ".cxx"}
skip_prefix = ("build", "android/app/build", "src/gen")
bad = []
with zipfile.ZipFile(os.environ["ZIP_OUT"], "w", zipfile.ZIP_DEFLATED) as z:
    z.write(exe_src, exe_name)
    for dp, dns, fns in os.walk(root):
        rel = os.path.relpath(dp, root)
        dns[:] = [d for d in dns if d not in skip_dirs
                  and not (rel == "." and d.startswith("build"))]
        if rel.startswith(skip_prefix[1:]) or rel == "src/gen":
            dns[:] = []; continue
        for fn in fns:
            r = fn if rel == "." else f"{rel}/{fn}"
            if r.startswith("src/gen/") or r == "rom.cfg" or r == "compilar.log":
                continue
            if fn.lower().endswith((".sfc", ".smc", ".srm", ".keystore", ".jks", ".apk")):
                bad.append(r); continue
            if r == exe_name:
                continue
            z.write(os.path.join(dp, fn), r)
    z.writestr("LEEME-SETUP.txt",
        "BigRunRecomp %s (setup PC)\n\n"
        "1. Abre %s y escoge tu copia legal del juego en el launcher.\n"
        "   SHA-256 esperado: %s\n"
        "2. Puedes jugar ya (intérprete) o pulsar Generate & rebuild:\n"
        "   compila el código AOT en TU PC desde TU copia para\n"
        "   rendimiento completo y relanza el juego compilado.\n"
        "   Necesita cmake + compilador C + python3 (o el pack de\n"
        "   herramientas que el propio launcher descarga).\n"
        "Nada del juego viene en este ZIP: ni ROM ni código generado.\n"
        % (os.environ["VERSION"], exe_name, os.environ["EXPECTED_SHA256"]))
if bad:
    raise SystemExit(f"archivos prohibidos en el árbol: {bad}")
print("setup zip ok")
PYEOF
  [ -s "$zip" ] || { echo "[ERROR] setup zip no generado"; return 1; }
  echo " [OK] $zip  SHA-256: $(sha256sum "$zip" | awk '{print $1}')"
  note "Setup $plat: OK -> $zip"
}

FAIL=0
run_platform() { # nombre funcion
  if $2; then
    : # la función ya anotó su línea OK en el RESUMEN
  else
    note "$1: FALLO (revisa compilar.log; no se generó su ZIP en dist/)"
    FAIL=1
  fi
}
case "$TARGET" in
  linux)   run_platform Linux   build_linux ;;
  windows) run_platform Windows build_windows ;;
  android) run_platform Android build_android ;;
  todo)
    run_platform Linux   build_linux
    run_platform Windows build_windows
    run_platform Android build_android
    ;;
  dist)
    run_platform "Linux sin-codigo"   "build_linux sin-codigo"
    run_platform "Windows sin-codigo" "build_windows sin-codigo"
    run_platform "Android sin-codigo" "build_android sin-codigo"
    ;;
  setup)
    run_platform "Setup Linux"   "build_setup linux"
    run_platform "Setup Windows" "build_setup windows"
    ;;
esac
finish "$FAIL"
