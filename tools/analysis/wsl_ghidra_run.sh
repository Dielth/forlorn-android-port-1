#!/bin/bash
# Ejecuta un script de Ghidra sobre el proyecto YA analizado (sin reanalizar, solo lectura).
# Uso: wsl_ghidra_run.sh <Script.java> [args...]
set -uo pipefail
. "$HOME/tools/env.sh"
WIN="${FORLORN_WORK:?define FORLORN_WORK (carpeta de trabajo)}"
S="$HOME/ghidra_scripts"; mkdir -p "$S" "$WIN/ghidra"
cp "$WIN/ghidra_scripts/"*.java "$S/"
SCRIPT="$1"; shift
"$GHIDRA_HOME/support/analyzeHeadless" "$HOME/ghidra_projects" Forlorn \
  -process Forlorn -noanalysis -readOnly \
  -scriptPath "$S" -postScript "$SCRIPT" "$@" \
  -log "$WIN/ghidra/ghidra_run.log" 2>&1 | grep -E "FL_|SCRIPT ERROR|Exception|ERROR" | head -20
echo "codigo de salida: ${PIPESTATUS[0]}"
