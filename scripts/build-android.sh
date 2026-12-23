#!/usr/bin/env bash
# BigRunRecomp - compila el APK Android (arm64-v8a, minSdk 28).
# Uso: ./scripts/build-android.sh
# Requiere: código ya generado en src/gen (COMPILAR-TODO.sh lo genera
# desde tu copia), JDK 17 + SDK 35 + NDK 27.1.12297006 + CMake 3.31.1
# (scripts/install-android-tools.sh los prepara).
# Tu copia NO se empaqueta en el APK: al abrir la app, el launcher
# te pedirá seleccionarla. Firma debug local (instalable para pruebas).
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

[ -d src/gen ] && ls src/gen/*.c >/dev/null 2>&1 || {
  echo "[ERROR] Falta src/gen: genera el código desde tu copia primero" >&2
  echo "        (./COMPILAR-TODO.sh android /ruta/a/tu/copia.sfc)." >&2
  exit 1
}

# Herramientas (instala si faltan; captura JAVA_HOME/ANDROID_HOME).
TOOLS_OUT="$(bash scripts/install-android-tools.sh)" || {
  echo "$TOOLS_OUT" >&2
  echo "[ERROR] install-android-tools falló." >&2
  exit 1
}
echo "$TOOLS_OUT"
JAVA_HOME="$(echo "$TOOLS_OUT" | sed -n 's/^JAVA_HOME=//p' | tail -1)"
ANDROID_HOME="$(echo "$TOOLS_OUT" | sed -n 's/^ANDROID_HOME=//p' | tail -1)"
export JAVA_HOME ANDROID_HOME ANDROID_SDK_ROOT="$ANDROID_HOME"
export PATH="$HOME/.cargo/bin:$ANDROID_HOME/platform-tools:$PATH"

# Fuentes Java de SDL3 (SDLActivity) desde el tarball fijado por el
# framework, verificadas por SHA-256; no se versionan en el repo.
SDL_VER="3.4.10"
SDL_SHA256="12b34280415ec8418c864408b93d008a20a6530687ee613d60bfbd20411f2785"
JAVA_DST="android/app/src/main/java/org/libsdl/app"
if [ ! -f "$JAVA_DST/SDLActivity.java" ]; then
  echo " Descargando SDL $SDL_VER (fuentes Java de SDLActivity)..."
  CACHE="$HOME/.cache/bigrunrecomp"
  mkdir -p "$CACHE"
  TARBALL="$CACHE/SDL3-$SDL_VER.tar.gz"
  if [ ! -f "$TARBALL" ]; then
    for i in 1 2 3; do
      curl -fL -o "$TARBALL.tmp" \
        "https://github.com/libsdl-org/SDL/releases/download/release-$SDL_VER/SDL3-$SDL_VER.tar.gz" \
        && mv "$TARBALL.tmp" "$TARBALL" && break
      echo "[AVISO] Descarga SDL falló (intento $i/3)"; sleep $((i * 5))
    done
  fi
  [ -f "$TARBALL" ] || { echo "[ERROR] No se pudo descargar SDL." >&2; exit 1; }
  ACTUAL="$(sha256sum "$TARBALL" | awk '{print $1}')"
  [ "$ACTUAL" = "$SDL_SHA256" ] || {
    echo "[ERROR] SHA-256 de SDL no coincide: $ACTUAL" >&2
    rm -f "$TARBALL"; exit 1; }
  mkdir -p "$JAVA_DST"
  # Limpia una extracción anterior mal anidada (org/libsdl/app/org/...).
  rm -rf "$JAVA_DST/org"
  tar -xzf "$TARBALL" -C "$JAVA_DST" --strip-components=9 \
    "SDL3-$SDL_VER/android-project/app/src/main/java/org/libsdl/app" || {
    echo "[ERROR] No se pudieron extraer las fuentes Java de SDL." >&2; exit 1; }
fi
echo " [OK] SDLActivity presente."

# Gradle 8.7 en caché (sin wrapper jar en el repo).
GRADLE_VER="8.9"
GRADLE_HOME="$HOME/.cache/bigrunrecomp/gradle-$GRADLE_VER"
if [ ! -x "$GRADLE_HOME/bin/gradle" ]; then
  echo " Descargando Gradle $GRADLE_VER..."
  mkdir -p "$HOME/.cache/bigrunrecomp"
  ZIP="$HOME/.cache/bigrunrecomp/gradle-$GRADLE_VER-bin.zip"
  for i in 1 2 3; do
    curl -fL -o "$ZIP.tmp" \
      "https://services.gradle.org/distributions/gradle-$GRADLE_VER-bin.zip" \
      && mv "$ZIP.tmp" "$ZIP" && break
    echo "[AVISO] Descarga Gradle falló (intento $i/3)"; sleep $((i * 5))
  done
  [ -f "$ZIP" ] || { echo "[ERROR] No se pudo descargar Gradle." >&2; exit 1; }
  (cd "$HOME/.cache/bigrunrecomp" && unzip -qo "$ZIP") || exit 1
fi
echo " [OK] Gradle: $("$GRADLE_HOME/bin/gradle" --version 2>/dev/null | grep '^Gradle')"

export GRADLE_OPTS="${GRADLE_OPTS:-} -Djava.net.preferIPv4Stack=true"
export GRADLE_USER_HOME="$HOME/.cache/bigrunrecomp/gradle-home"; mkdir -p "$GRADLE_USER_HOME"
# Si la red usa una CA propia (SSL_CERT_FILE), Java necesita su truststore.
if [ -n "${SSL_CERT_FILE:-}" ] && [ -f "${SSL_CERT_FILE:-}" ]; then
  TS="$HOME/.cache/bigrunrecomp/cacerts"
  if [ ! -f "$TS" ]; then
    cp "$JAVA_HOME/lib/security/cacerts" "$TS" 2>/dev/null || true
    _i=0
    for _crt in "$SSL_CERT_FILE" /usr/local/share/ca-certificates/*.crt; do
      [ -f "$_crt" ] || continue
      _i=$((_i + 1))
      "$JAVA_HOME/bin/keytool" -importcert -noprompt -trustcacerts \
        -alias "red-local-$_i" -file "$_crt" -keystore "$TS" \
        -storepass changeit >/dev/null 2>&1 || true
    done
  fi
  if [ -f "$TS" ]; then
    export GRADLE_OPTS="$GRADLE_OPTS -Djavax.net.ssl.trustStore=$TS -Djavax.net.ssl.trustStorePassword=changeit"
    grep -qs trustStore "$GRADLE_USER_HOME/gradle.properties" 2>/dev/null || \
      printf 'systemProp.javax.net.ssl.trustStore=%s\nsystemProp.javax.net.ssl.trustStorePassword=changeit\n' "$TS" >> "$GRADLE_USER_HOME/gradle.properties"
  fi
fi
export GRADLE_USER_HOME="$HOME/.cache/bigrunrecomp/gradle-home"
mkdir -p "$GRADLE_USER_HOME"
# Gradle no lee https_proxy: genera sus systemProp si el entorno lo define.
if [ -n "${https_proxy:-${HTTPS_PROXY:-}}" ] && [ ! -f "$GRADLE_USER_HOME/gradle.properties" ]; then
  python3 - "$GRADLE_USER_HOME/gradle.properties" <<'PYEOF'
import os,sys,urllib.parse
u=urllib.parse.urlparse(os.environ.get('https_proxy') or os.environ.get('HTTPS_PROXY',''))
lines=[]
for scheme in ('http','https'):
    lines += [f"systemProp.{scheme}.proxyHost={u.hostname}",
              f"systemProp.{scheme}.proxyPort={u.port}"]
    lines.append(f"systemProp.{scheme}.nonProxyHosts=localhost|127.0.0.1")
    if u.username:
        lines += [f"systemProp.{scheme}.proxyUser={urllib.parse.unquote(u.username)}",
                  f"systemProp.{scheme}.proxyPassword={urllib.parse.unquote(u.password or '')}"]
open(sys.argv[1],'w').write("\n".join(lines)+"\n")
PYEOF
fi
# Clave debug local para firmar el APK de pruebas (nunca va en el repo).
if [ ! -f "$HOME/.android/debug.keystore" ]; then
  mkdir -p "$HOME/.android"
  "$JAVA_HOME/bin/keytool" -genkeypair -v -keystore "$HOME/.android/debug.keystore" \
    -storepass android -alias androiddebugkey -keypass android \
    -keyalg RSA -keysize 2048 -validity 10000 \
    -dname "CN=Android Debug,O=Android,C=US" >/dev/null 2>&1 || true
fi
# Parche recomp-ui Android/SDL3: sin él el launcher pide OpenGL de
# escritorio (3.3 core) en el teléfono, falla el contexto GLES y la
# app muere en negro sin mensaje. Idempotente.
# + recomp-ui-hide-mods-ui.patch: oculta el botón Mods del launcher
# (este título no trae mods; el loader queda intacto).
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
    git -C snesrecomp apply "../$PATCH" || { echo "[ERROR] No se pudo aplicar $PATCH" >&2; exit 1; }
    echo " [OK] Parche $PATCH aplicado."
  else
    echo "[ERROR] $PATCH no aplica limpio sobre snesrecomp fijado." >&2; exit 1
  fi
done
for PATCH in patches/recomp-ui-android-sdl3-gles2.patch \
             patches/recomp-ui-hide-mods-ui.patch; do
  [ -f "$PATCH" ] || continue
  if git -C recomp-ui apply --reverse --check "../$PATCH" >/dev/null 2>&1; then
    echo " [OK] Parche $PATCH ya aplicado."
  elif git -C recomp-ui apply --check "../$PATCH" >/dev/null 2>&1; then
    git -C recomp-ui apply "../$PATCH" || {
      echo "[ERROR] No se pudo aplicar $PATCH" >&2; exit 1; }
    echo " [OK] Parche $PATCH aplicado."
  else
    echo "[ERROR] $PATCH no aplica limpio sobre recomp-ui fijado." >&2
    exit 1
  fi
done

# Assets del launcher dentro del APK: recomp-ui los busca en
# filesDir/assets/{fonts,img}; MainActivity los extrae al arrancar
# desde assets/launcher-assets/. Sin esto el launcher abre sin
# fuentes ni imágenes en Android (en escritorio van junto al exe).
ASSETS_DST="android/app/src/main/assets/launcher-assets"
rm -rf "$ASSETS_DST"
mkdir -p "$ASSETS_DST/fonts" "$ASSETS_DST/img"
cp recomp-ui/assets/common/fonts/LatoLatin-Regular.ttf \
   recomp-ui/assets/common/fonts/LatoLatin-Bold.ttf \
   recomp-ui/assets/common/fonts/OpenMoji-black-glyf.ttf \
   recomp-ui/assets/common/fonts/NotoSansSymbols2-Regular.ttf \
   "$ASSETS_DST/fonts/" || { echo "[ERROR] Faltan fuentes recomp-ui" >&2; exit 1; }
cp recomp-ui/assets/common/img/brand_mark.tga \
   recomp-ui/assets/common/img/verdict_ok.tga \
   recomp-ui/assets/common/img/verdict_warn.tga \
   recomp-ui/assets/common/img/verdict_bad.tga \
   recomp-ui/assets/common/img/verdict_none.tga \
   recomp-ui/assets/common/img/flags.png \
   recomp-ui/assets/consoles/snes/img/pad.tga \
   "$ASSETS_DST/img/" || { echo "[ERROR] Faltan imágenes recomp-ui" >&2; exit 1; }
echo " [OK] Assets del launcher preparados para el APK."

echo "sdk.dir=$ANDROID_HOME" > android/local.properties
# Red con proxy que bloquea el TLS de Gradle: repositorio Maven local
# en disco, precargado con curl artefacto a artefacto según pida Gradle.
MAVEN_LOCAL="$HOME/.cache/bigrunrecomp/maven-local"
if [ -n "${https_proxy:-${HTTPS_PROXY:-}}" ]; then
  mkdir -p "$MAVEN_LOCAL/google" "$MAVEN_LOCAL/central"
  export BIGRUN_MAVEN_MIRROR="file://$MAVEN_LOCAL"
  sed -i '/proxyHost\|proxyPort\|proxyUser\|proxyPassword/d' "$GRADLE_USER_HOME/gradle.properties" 2>/dev/null || true
fi
run_gradle() {
  local log="$HOME/.cache/bigrunrecomp/gradle-build.log" i paths p rel url
  for i in $(seq 1 60); do
    if "$GRADLE_HOME/bin/gradle" -p android assembleRelease --console=plain \
         "${GRADLE_EXTRA[@]}" --max-workers=1 --no-daemon > "$log" 2>&1; then
      cat "$log"; return 0
    fi
    paths="$(grep -oE 'file:/[^ ]+' "$log" | sed 's#file:##' | sort -u)"
    if [ -z "$paths" ] || [ -z "${BIGRUN_MAVEN_MIRROR:-}" ]; then
      cat "$log"; return 1
    fi
    echo " Precargando artefactos Maven (ronda $i)..."
    for p in $paths; do
      rel="${p#$MAVEN_LOCAL/}"
      case "$rel" in
        google/*) url="https://dl.google.com/dl/android/maven2/${rel#google/}" ;;
        central/*) url="https://repo.maven.apache.org/maven2/${rel#central/}" ;;
        *) continue ;;
      esac
      mkdir -p "$(dirname "$p")"
      curl -fsSL -o "$p" "$url" || rm -f "$p"
    done
  done
  cat "$log"; return 1
}
GRADLE_EXTRA=()
[ -f "$HOME/.cache/bigrunrecomp/cacerts" ] && GRADLE_EXTRA=(-Djavax.net.ssl.trustStore="$HOME/.cache/bigrunrecomp/cacerts" -Djavax.net.ssl.trustStorePassword=changeit)
run_gradle || {
  echo "[ERROR] Gradle falló; revisa la salida y compilar.log." >&2
  exit 1
}

APK="$(ls -t android/app/build/outputs/apk/release/*.apk 2>/dev/null | head -n1 || true)"
if [ -z "$APK" ] || [ ! -s "$APK" ]; then
  echo "[ERROR] Gradle terminó pero no hay APK válido." >&2
  exit 1
fi

# Guardia: dentro del APK no puede ir la ROM, saves ni claves.
# (Sin grep -q sobre tubería: con pipefail, SIGPIPE daría falso fallo.)
APK_LIST="$(unzip -l "$APK")"
if printf '%s\n' "$APK_LIST" | grep -iE '\.(sfc|smc|srm|keystore|jks)$|rom\.cfg' >/dev/null; then
  echo "[ERROR] El APK contiene archivos prohibidos; no se entrega." >&2
  exit 1
fi
# Guardia SDL estático: SDL3 va dentro de libmain.so, sin libSDL3.so.
# La actividad debe ser la nuestra (getLibraries() = {"main"}); con la
# SDLActivity por defecto la app muere al abrir en el teléfono con
# 'dlopen failed: library "libSDL3.so" not found'.
if ! printf '%s\n' "$APK_LIST" | grep 'lib/arm64-v8a/libmain\.so' >/dev/null; then
  echo "[ERROR] El APK no lleva lib/arm64-v8a/libmain.so." >&2
  exit 1
fi
AAPT2="$(ls "$ANDROID_HOME"/build-tools/*/aapt2 2>/dev/null | sort -V | tail -1)"
if [ -n "$AAPT2" ]; then
  MANIFEST_TREE="$("$AAPT2" dump xmltree "$APK" --file AndroidManifest.xml 2>/dev/null || true)"
  if ! printf '%s\n' "$MANIFEST_TREE" | grep 'org.bigrunrecomp.app.MainActivity' >/dev/null; then
    echo "[ERROR] La actividad del APK no es org.bigrunrecomp.app.MainActivity." >&2
    echo "        Con SDLActivity por defecto buscaría libSDL3.so y fallaría." >&2
    exit 1
  fi
  echo " [OK] Actividad MainActivity (carga solo libmain.so, SDL3 estático)."
fi
if ! printf '%s\n' "$APK_LIST" | grep 'assets/launcher-assets/fonts/LatoLatin-Regular.ttf' >/dev/null; then
  echo "[ERROR] El APK no lleva los assets del launcher." >&2
  exit 1
fi
echo " [OK] Assets del launcher dentro del APK."
echo "APK listo: $ROOT/$APK ($(stat -c%s "$APK") bytes)"
echo "APK_SHA256=$(sha256sum "$APK" | awk '{print $1}')"
