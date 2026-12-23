#!/usr/bin/env bash
# Empaqueta la fuente entregable: ~/workspace/BigRunRecomp-builds.zip
# (o la ruta pasada como argumento).
#
# Contenido: archivos tracked + submódulos + assets del launcher de
# Android. Nunca ROM, src/gen, rom.cfg, saves ni claves (auditoría
# al final; si aparece algo prohibido, no se entrega).
#
# CRÍTICO: todos los timestamps se fijan en el pasado (2000-01-01).
# El ZIP guarda horas sin zona horaria; si se crea en UTC y se
# extrae en UTC-6, los fuentes quedan fechados ~6 h EN EL FUTURO y
# Ninja reconfigura CMake en bucle infinito ("Re-running CMake"
# sin compilar). Con fechas fijas pasadas eso no puede pasar en
# ninguna zona horaria. COMPILAR-TODO.sh además normaliza fechas
# futuras al arrancar, por si el ZIP viene de otro sitio.
set -euo pipefail
cd "$(dirname "$0")/.."
OUT="${1:-$HOME/workspace/BigRunRecomp-builds.zip}"
STAGE="$(mktemp -d)"
trap 'rm -rf "$STAGE"' EXIT

git ls-files --recurse-submodules > "$STAGE/list.txt"
# Assets del launcher que viven en el APK (no tracked).
find android/app/src/main/assets/launcher-assets -type f >> "$STAGE/list.txt" 2>/dev/null || true
sort -u "$STAGE/list.txt" -o "$STAGE/list.txt"

mkdir -p "$STAGE/tree"
# cp --parents conserva rutas; -a conserva permisos (ejecutables).
while IFS= read -r f; do
  [ -f "$f" ] && cp --parents -a "$f" "$STAGE/tree/"
done < "$STAGE/list.txt"

# Auditoría: todo perfil referenciado en recomp/generate.toml debe
# viajar en el ZIP. Si falta (p. ej. empaquetar antes de commitear
# perfiles nuevos), la generación AOT del jugador falla con
# "missing or external recipe profile". No entregar así.
python3 - "$STAGE/tree" <<'PYEOF'
import pathlib, re, sys
tree = pathlib.Path(sys.argv[1])
toml = (tree / "recomp/generate.toml").read_text()
refs = re.findall(r'"(profiles/[^"]+)"', toml)
missing = [r for r in refs if not (tree / "recomp" / r).is_file()]
if missing:
    print("[ERROR] perfiles referenciados ausentes del ZIP:", file=sys.stderr)
    for r in missing:
        print("  recomp/" + r, file=sys.stderr)
    sys.exit(1)
print(f"[OK] perfiles de generate.toml en el ZIP: {len(refs)}")
PYEOF

# Auditoría: nada prohibido en el árbol a empaquetar.
if find "$STAGE/tree" \( -iname '*.sfc' -o -iname '*.smc' -o -iname '*.srm' \
     -o -iname '*.keystore' -o -iname '*.jks' -o -path '*/src/gen/*' \
     -o -name 'rom.cfg' -o -name 'local.properties' -o -iname '*.apk' \) \
     | grep -q .; then
  echo "[ERROR] el árbol contiene archivos prohibidos; no empaqueto." >&2
  find "$STAGE/tree" \( -iname '*.sfc' -o -iname '*.smc' -o -iname '*.srm' \
     -o -iname '*.keystore' -o -iname '*.jks' -o -path '*/src/gen/*' \
     -o -name 'rom.cfg' -o -name 'local.properties' -o -iname '*.apk' \) >&2
  exit 1
fi

find "$STAGE/tree" -exec touch -d "@946684800" {} +
rm -f "$OUT"
(cd "$STAGE/tree" && zip -qrX "$OUT" .)
echo "[OK] $OUT"
echo "     archivos: $(unzip -Z1 "$OUT" | wc -l)"
echo "     SHA-256:  $(sha256sum "$OUT" | awk '{print $1}')"
