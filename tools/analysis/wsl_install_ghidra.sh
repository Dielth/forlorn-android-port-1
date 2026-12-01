#!/bin/bash
# Instala JDK 21 (Temurin) y Ghidra 12.2 en ~/tools del usuario actual de WSL. Sin sudo. Reanudable y verificado.
set -uo pipefail

JDK_VER="21.0.13+9"
JDK_FILE="OpenJDK21U-jdk_x64_linux_hotspot_21.0.13_9.tar.gz"
JDK_URL="https://github.com/adoptium/temurin21-binaries/releases/download/jdk-21.0.13%2B9/${JDK_FILE}"
GH_TAG="Ghidra_12.2_build"
GH_FILE="ghidra_12.2_PUBLIC_20261016.zip"
GH_URL="https://github.com/NationalSecurityAgency/ghidra/releases/download/${GH_TAG}/${GH_FILE}"

T="$HOME/tools"; D="$T/dl"
mkdir -p "$D" && cd "$D" || exit 1
log() { echo "[$(date +%H:%M:%S)] $*"; }

# descarga reanudable: fetch <url> <archivo> <bytes_esperados>
fetch() {
  local url="$1" out="$2" want="$3" i have
  for i in $(seq 1 40); do
    have=$(stat -c %s "$out" 2>/dev/null || echo 0)
    if [ "$have" = "$want" ]; then log "$out completo ($have B)"; return 0; fi
    curl -fL --connect-timeout 20 --max-time 900 -C - -o "$out" "$url" || true
    have=$(stat -c %s "$out" 2>/dev/null || echo 0)
    log "$out intento $i: $have / $want B"
    [ "$have" = "$want" ] && return 0
    sleep 5
  done
  return 1
}

log "== JDK =="
fetch "$JDK_URL" jdk.tar.gz 207858352 || { log "FALLO descarga JDK"; exit 2; }
curl -fsL -o jdk.sha256 "${JDK_URL}.sha256.txt" || { log "FALLO al bajar el checksum del JDK"; exit 3; }
exp=$(cut -d' ' -f1 jdk.sha256); got=$(sha256sum jdk.tar.gz | cut -d' ' -f1)
log "JDK sha256 esperado=$exp"; log "JDK sha256 calculado=$got"
[ "$exp" = "$got" ] || { log "CHECKSUM JDK NO COINCIDE"; exit 4; }
tar -xzf jdk.tar.gz -C "$T" && log "JDK extraido en $T"

log "== Ghidra =="
size=$(curl -sIL "$GH_URL" | tr -d '\r' | awk 'tolower($1)=="content-length:"{l=$2} END{print l}')
log "Ghidra tamano anunciado: $size B"
fetch "$GH_URL" ghidra.zip "$size" || { log "FALLO descarga Ghidra"; exit 5; }
# checksum publicado en las notas de la release
expg=$(curl -fsL "https://api.github.com/repos/NationalSecurityAgency/ghidra/releases/tags/${GH_TAG}" | python3 -c "
import json,re,sys
b=json.load(sys.stdin).get('body','') or ''
m=re.search(r'(?i)sha-?256[^0-9a-f]{0,40}([0-9a-f]{64})',b)
print(m.group(1).lower() if m else '')")
gotg=$(sha256sum ghidra.zip | cut -d' ' -f1)
log "Ghidra sha256 publicado=${expg:-NO ENCONTRADO en las notas}"; log "Ghidra sha256 calculado=$gotg"
if [ -n "$expg" ] && [ "$expg" != "$gotg" ]; then log "CHECKSUM GHIDRA NO COINCIDE"; exit 6; fi
python3 - <<'PY'
import os, zipfile
home = os.path.expanduser('~/tools')
dest = os.path.abspath(home)
z = zipfile.ZipFile(os.path.join(home, 'dl', 'ghidra.zip'))
bad = z.testzip()
assert bad is None, 'zip corrupto: %s' % bad
n = 0
for i in z.infolist():
    t = os.path.abspath(os.path.join(dest, i.filename))
    if not (t == dest or t.startswith(dest + os.sep)):
        continue                                   # ruta peligrosa
    if i.is_dir():
        os.makedirs(t, exist_ok=True); continue
    os.makedirs(os.path.dirname(t), exist_ok=True)
    with z.open(i) as s, open(t, 'wb') as o:
        o.write(s.read())
    mode = (i.external_attr >> 16) & 0o777
    if mode: os.chmod(t, mode)
    n += 1
print('Ghidra: %d archivos extraidos' % n)
PY
GH_DIR=$(ls -d "$T"/ghidra_12.2_PUBLIC* 2>/dev/null | head -1)
log "Ghidra en: $GH_DIR"

log "== Verificacion =="
export JAVA_HOME="$T/jdk-${JDK_VER}"
export PATH="$JAVA_HOME/bin:$PATH"
java -version 2>&1 | sed 's/^/  /'
log "javac: $(javac -version 2>&1)"
du -sh "$JAVA_HOME" "$GH_DIR" 2>/dev/null | sed 's/^/  /'
log "decompile (binario nativo) ejecutable?: $(ls -l "$GH_DIR"/Ghidra/Features/Decompiler/os/linux_x86_64/decompile 2>&1 | cut -c1-60)"
log "analyzeHeadless ejecutable?: $(ls -l "$GH_DIR"/support/analyzeHeadless 2>&1 | cut -c1-60)"
echo "export JAVA_HOME=$JAVA_HOME" > "$T/env.sh"
echo "export PATH=\$JAVA_HOME/bin:\$PATH" >> "$T/env.sh"
echo "export GHIDRA_HOME=$GH_DIR" >> "$T/env.sh"
log "entorno guardado en $T/env.sh"
log "HECHO"
