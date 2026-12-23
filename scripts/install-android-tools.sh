#!/usr/bin/env bash
# BigRunRecomp - instala JDK 17 + Android SDK/NDK si faltan (idempotente).
# Patrón robusto: caché en ~/Android/Sdk, reintentos de descarga, log claro.
# Uso: ./scripts/install-android-tools.sh
# Deja JAVA_HOME/ANDROID_HOME exportados para el proceso que lo sourcea;
# si se ejecuta como subproceso, imprime los valores al final.
set -uo pipefail

SDK_ROOT="${ANDROID_SDK_ROOT:-${ANDROID_HOME:-$HOME/Android/Sdk}}"
NDK_VER="27.1.12297006"
CMDLINE_URL="https://dl.google.com/android/repository/commandlinetools-linux-11076708_latest.zip"

retry() { # retry <veces> <cmd...>
  local n="$1"; shift
  local i
  for i in $(seq 1 "$n"); do
    "$@" && return 0
    echo "[AVISO] Falló (intento $i/$n): $*"
    sleep $((i * 5))
  done
  return 1
}

# ---------- JDK 17 ----------
find_jdk17() {
  local cand
  for cand in "${JAVA_HOME:-}" "$HOME/.cache/bigrunrecomp/jdk17" /usr/lib/jvm/java-17-openjdk-amd64 \
              /usr/lib/jvm/java-17-openjdk-arm64 /usr/lib/jvm/java-1.17.0-openjdk-amd64; do
    [ -n "$cand" ] && [ -x "$cand/bin/java" ] || continue
    if "$cand/bin/java" -version 2>&1 | head -n1 | grep -q '"17'; then
      echo "$cand"; return 0
    fi
  done
  return 1
}
if ! JAVA_HOME="$(find_jdk17)"; then
  echo " Instalando OpenJDK 17..."
  if command -v apt-get >/dev/null 2>&1 && sudo apt-get install -y openjdk-17-jdk unzip curl; then
    :
  else
    # Respaldo sin apt/sudo: Temurin 17 en caché de usuario.
    echo " apt no disponible o falló; descargo Temurin 17 en ~/.cache..."
    mkdir -p "$HOME/.cache/bigrunrecomp/jdk17"
    retry 3 curl -fL -o "$HOME/.cache/bigrunrecomp/jdk17.tar.gz" \
      "https://api.adoptium.net/v3/binary/latest/17/ga/linux/x64/jdk/hotspot/normal/eclipse" || {
      echo "[ERROR] No se pudo descargar JDK 17." >&2; exit 1; }
    tar -xzf "$HOME/.cache/bigrunrecomp/jdk17.tar.gz" \
      -C "$HOME/.cache/bigrunrecomp/jdk17" --strip-components=1 || exit 1
  fi
  JAVA_HOME="$(find_jdk17)" || { echo "[ERROR] JDK 17 no localizado tras instalar." >&2; exit 1; }
fi
export JAVA_HOME
echo " [OK] JDK: $("$JAVA_HOME/bin/java" -version 2>&1 | head -n1) ($JAVA_HOME)"

# ---------- SDK cmdline-tools ----------
SDKMANAGER="$SDK_ROOT/cmdline-tools/latest/bin/sdkmanager"
if [ ! -x "$SDKMANAGER" ]; then
  echo " Descargando Android command-line tools..."
  command -v curl >/dev/null 2>&1 || { echo "[ERROR] Falta curl." >&2; exit 1; }
  command -v unzip >/dev/null 2>&1 || {
    sudo apt-get install -y unzip || { echo "[ERROR] Falta unzip." >&2; exit 1; }; }
  mkdir -p "$SDK_ROOT/cmdline-tools"
  mkdir -p "$HOME/.cache/bigrunrecomp"; TMP_ZIP="$(mktemp "$HOME/.cache/bigrunrecomp/cmdline-tools-XXXXXX.zip")"
  retry 3 curl -fL -o "$TMP_ZIP" "$CMDLINE_URL" || {
    echo "[ERROR] No se pudieron descargar las cmdline-tools." >&2; exit 1; }
  rm -rf "$HOME/.cache/bigrunrecomp/cmdline-tools-extract" "$SDK_ROOT/cmdline-tools/latest"
  mkdir -p "$HOME/.cache/bigrunrecomp/cmdline-tools-extract"
  unzip -q "$TMP_ZIP" -d "$HOME/.cache/bigrunrecomp/cmdline-tools-extract" || exit 1
  mv "$HOME/.cache/bigrunrecomp/cmdline-tools-extract/cmdline-tools" "$SDK_ROOT/cmdline-tools/latest"
  rm -f "$TMP_ZIP"
fi
export ANDROID_HOME="$SDK_ROOT" ANDROID_SDK_ROOT="$SDK_ROOT"
# Java no lee https_proxy: pásalo a sdkmanager si el entorno lo define.
if [ -n "${https_proxy:-${HTTPS_PROXY:-}}" ]; then
  _proxy="${https_proxy:-$HTTPS_PROXY}"
  _host="$(echo "$_proxy" | sed -E 's#^[a-z]+://([^/@:]+@)?([^:/]+).*#\2#')"
  _port="$(echo "$_proxy" | sed -nE 's#^[a-z]+://([^/@:]+@)?[^:/]+:([0-9]+).*#\2#p')"
  if [ -n "$_host" ] && [ -n "$_port" ]; then
    export JAVA_OPTS="${JAVA_OPTS:-} -Dhttps.proxyHost=$_host -Dhttps.proxyPort=$_port -Dhttp.proxyHost=$_host -Dhttp.proxyPort=$_port"
    _auth="$(echo "$_proxy" | sed -nE 's#^[a-z]+://([^/@]+)@.*#\1#p')"
    if [ -n "$_auth" ]; then
      _user="${_auth%%:*}"; _pass="${_auth#*:}"
      export JAVA_OPTS="$JAVA_OPTS -Dhttps.proxyUser=$_user -Dhttps.proxyPassword=$_pass -Dhttp.proxyUser=$_user -Dhttp.proxyPassword=$_pass -Djdk.http.auth.tunneling.disabledSchemes="
    fi
  fi
fi
echo " [OK] SDK: $SDK_ROOT"

# ---------- paquetes fijados ----------
need=()
[ -d "$SDK_ROOT/platform-tools" ] || need+=("platform-tools")
[ -d "$SDK_ROOT/platforms/android-35" ] || need+=("platforms;android-35")
[ -d "$SDK_ROOT/build-tools/35.0.0" ] || need+=("build-tools;35.0.0")
[ -d "$SDK_ROOT/ndk/$NDK_VER" ] || need+=("ndk;$NDK_VER")
[ -x "$SDK_ROOT/cmake/3.31.1/bin/cmake" ] || need+=("cmake;3.31.1")
if [ "${#need[@]}" -gt 0 ]; then
  echo " Instalando paquetes Android: ${need[*]}"
  yes | "$SDKMANAGER" --sdk_root="$SDK_ROOT" --licenses >/dev/null 2>&1 || true
  if ! retry 2 "$SDKMANAGER" --sdk_root="$SDK_ROOT" "${need[@]}"; then
    # Respaldo: descarga directa de los paquetes fijados (p. ej. si
    # sdkmanager no atraviesa el proxy de la red).
    echo " sdkmanager falló; pruebo descarga directa de paquetes..."
    BASE="https://dl.google.com/android/repository"
    fetch_pkg() { # zip destino
      local tmp; mkdir -p "$HOME/.cache/bigrunrecomp"; tmp="$(mktemp "$HOME/.cache/bigrunrecomp/sdkpkg-XXXXXX.zip")"
      retry 3 curl -fL -o "$tmp" "$BASE/$1" || return 1
      rm -rf "$HOME/.cache/bigrunrecomp/sdkpkg-extract"; mkdir -p "$HOME/.cache/bigrunrecomp/sdkpkg-extract" "$2"
      unzip -q "$tmp" -d "$HOME/.cache/bigrunrecomp/sdkpkg-extract" || return 1
      local count; count="$(find "$HOME/.cache/bigrunrecomp/sdkpkg-extract" -mindepth 1 -maxdepth 1 | wc -l)"
      if [ "$count" -eq 1 ] && [ -d "$(find "$HOME/.cache/bigrunrecomp/sdkpkg-extract" -mindepth 1 -maxdepth 1)" ]; then
        cp -r "$(find "$HOME/.cache/bigrunrecomp/sdkpkg-extract" -mindepth 1 -maxdepth 1)"/. "$2"/ || return 1
      else
        cp -r "$HOME/.cache/bigrunrecomp/sdkpkg-extract"/. "$2"/ || return 1
      fi
      rm -f "$tmp"
    }
    [ -d "$SDK_ROOT/platform-tools" ] || fetch_pkg platform-tools_r35.0.2-linux.zip "$SDK_ROOT/platform-tools" || true
    [ -d "$SDK_ROOT/platforms/android-35" ] || fetch_pkg platform-35_r02.zip "$SDK_ROOT/platforms/android-35" || true
    [ -d "$SDK_ROOT/build-tools/35.0.0" ] || fetch_pkg build-tools_r35_linux.zip "$SDK_ROOT/build-tools/35.0.0" || true
    [ -d "$SDK_ROOT/ndk/$NDK_VER" ] || fetch_pkg android-ndk-r27b-linux.zip "$SDK_ROOT/ndk/$NDK_VER" || true
    [ -x "$SDK_ROOT/cmake/3.31.1/bin/cmake" ] || { rm -rf "$SDK_ROOT/cmake/3.31.1"; fetch_pkg cmake-3.31.1-linux.zip "$SDK_ROOT/cmake/3.31.1"; } || true
    mkdir -p "$SDK_ROOT/licenses"
    printf '\n8933bad161af4178b1185d1a37fbf41ea5269c55\nd56f5187479451eabf01fb78af6dfcb131a6481e\n24333f8a63b6825ea9c5514f83c2829b004d1fee\n' > "$SDK_ROOT/licenses/android-sdk-license"
    printf '\n84831b9409646a918e30573bab4c9c91346d8abd\n' > "$SDK_ROOT/licenses/android-sdk-preview-license"
  fi
else
  echo " [OK] Paquetes Android ya presentes; no se toca sdkmanager."
fi
for d in "platforms/android-35" "build-tools/35.0.0" "ndk/$NDK_VER" "cmake/3.31.1"; do
  [ -d "$SDK_ROOT/$d" ] || { echo "[ERROR] Falta $SDK_ROOT/$d tras sdkmanager." >&2; exit 1; }
done
echo " [OK] Android listo: SDK 35 + NDK $NDK_VER + CMake 3.31.1"
echo "JAVA_HOME=$JAVA_HOME"
echo "ANDROID_HOME=$ANDROID_HOME"
