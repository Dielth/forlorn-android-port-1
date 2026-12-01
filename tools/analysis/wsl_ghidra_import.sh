#!/bin/bash
# Importa y analiza Forlorn (Mach-O ARMv7) con Ghidra en modo headless. El original NO se toca: se trabaja sobre una copia.
set -uo pipefail
. "$HOME/tools/env.sh"
SRC="${FORLORN_BIN:?define FORLORN_BIN (binario Mach-O extraido de TU IPA)}"
WIN="${FORLORN_WORK:?define FORLORN_WORK (carpeta de trabajo)}"
W="$HOME/work"; P="$HOME/ghidra_projects"; S="$HOME/ghidra_scripts"
mkdir -p "$W" "$P" "$S" "$WIN/ghidra"
cp "$WIN/ghidra_scripts/"*.java "$S/"
EXP="bec38202e8a1c9276279deea03bbda221e2e8639d1c6642384ff542f47082b81"   # SHA-256 del binario registrado en la Fase 0 (REA)
log() { echo "[$(date +%H:%M:%S)] $*"; }

cp "$SRC" "$W/Forlorn"
got=$(sha256sum "$W/Forlorn" | cut -d' ' -f1)
log "SHA-256 de la copia : $got"
log "SHA-256 esperado    : $EXP"
[ "$got" = "$EXP" ] || { log "EL BINARIO NO COINCIDE CON EL DE LA FASE 0: aborto"; exit 9; }

rm -rf "$P/Forlorn.rep" "$P/Forlorn.gpr"
log "== analyzeHeadless: importar + analizar =="
START=$(date +%s)
"$GHIDRA_HOME/support/analyzeHeadless" "$P" Forlorn \
  -import "$W/Forlorn" \
  -scriptPath "$S" \
  -postScript ListFunctions.java "$WIN/ghidra/functions.csv" \
  -log "$WIN/ghidra/ghidra_import.log" 2>&1 | grep -v '^\s*$' | tail -n 80
RC=${PIPESTATUS[0]}
log "analyzeHeadless termino con codigo $RC en $(( $(date +%s) - START )) s"
ls -l "$WIN/ghidra/" 2>&1 | sed 's/^/  /'
log "HECHO"
