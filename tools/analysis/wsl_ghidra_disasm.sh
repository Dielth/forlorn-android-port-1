#!/bin/bash
# Desensambla funciones (regex en archivo) sobre el proyecto ya analizado. Uso: wsl_ghidra_disasm.sh <salida.asm> <regexfile> [max]
set -uo pipefail
. "$HOME/tools/env.sh"
WIN="${FORLORN_WORK:?define FORLORN_WORK (carpeta de trabajo)}"
S="$HOME/ghidra_scripts"; mkdir -p "$S"
cp "$WIN/ghidra_scripts/"*.java "$S/"
"$GHIDRA_HOME/support/analyzeHeadless" "$HOME/ghidra_projects" Forlorn \
  -process Forlorn -noanalysis -readOnly \
  -scriptPath "$S" -postScript FL_Disasm.java "$1" "@$2" "${3:-60}" \
  -log "$WIN/ghidra/ghidra_run.log" 2>&1 | grep -E "FL_|SCRIPT ERROR|Exception|ERROR" | head -20
echo "codigo de salida: ${PIPESTATUS[0]}"
