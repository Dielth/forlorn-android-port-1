#!/bin/bash
# Instala Temurin JDK 25 en ~/tools (sin sudo), verifica el checksum, actualiza env.sh y elimina el JDK 21 que ya no sirve.
set -uo pipefail
T="$HOME/tools"; D="$T/dl"; mkdir -p "$D"; cd "$D" || exit 1
FILE="OpenJDK25U-jdk_x64_linux_hotspot_25.0.5_8.tar.gz"
URL="https://github.com/adoptium/temurin25-binaries/releases/download/jdk-25.0.5%2B8/${FILE}"
WANT=141341188
NEW="$T/jdk-25.0.5+8"
OLD="$T/jdk-21.0.13+9"
log() { echo "[$(date +%H:%M:%S)] $*"; }

for i in $(seq 1 40); do
  have=$(stat -c %s jdk25.tar.gz 2>/dev/null || echo 0)
  [ "$have" = "$WANT" ] && break
  curl -fL --connect-timeout 20 --max-time 600 -C - -o jdk25.tar.gz "$URL" || true
  have=$(stat -c %s jdk25.tar.gz 2>/dev/null || echo 0)
  log "intento $i: $have / $WANT B"
  [ "$have" = "$WANT" ] && break
  sleep 5
done
[ "$(stat -c %s jdk25.tar.gz)" = "$WANT" ] || { log "FALLO: descarga incompleta"; exit 2; }

curl -fsL -o jdk25.sha256 "${URL}.sha256.txt" || { log "FALLO al bajar el checksum"; exit 3; }
exp=$(cut -d' ' -f1 jdk25.sha256); got=$(sha256sum jdk25.tar.gz | cut -d' ' -f1)
log "sha256 esperado : $exp"; log "sha256 calculado: $got"
[ "$exp" = "$got" ] || { log "CHECKSUM NO COINCIDE: aborto (el JDK 21 se conserva)"; exit 4; }

tar -xzf jdk25.tar.gz -C "$T" || { log "FALLO al extraer"; exit 5; }
[ -x "$NEW/bin/java" ] || { log "no existe $NEW/bin/java"; exit 6; }
"$NEW/bin/java" -version 2>&1 | sed 's/^/  /'
log "javac: $("$NEW/bin/javac" -version 2>&1)"

# entorno -> JDK 25 (Ghidra 12.2 exige >= 25)
GH=$(ls -d "$T"/ghidra_12.2_PUBLIC | head -1)
{ echo "export JAVA_HOME=$NEW"; echo 'export PATH=$JAVA_HOME/bin:$PATH'; echo "export GHIDRA_HOME=$GH"; } > "$T/env.sh"
log "env.sh actualizado:"; sed 's/^/  /' "$T/env.sh"

# solo ahora, con el 25 verificado, se elimina el 21 (instalado por mi script, ruta fija)
if [ "$OLD" = "$T/jdk-21.0.13+9" ] && [ -d "$OLD" ]; then
  rm -rf "$OLD" "$D/jdk.tar.gz" "$D/jdk.sha256"
  log "JDK 21 eliminado ($OLD)"
fi
rm -f "$D/jdk25.tar.gz"      # el tarball ya esta extraido y verificado
du -sh "$T"/* 2>/dev/null | sed 's/^/  /'
log "JDK25 HECHO"
