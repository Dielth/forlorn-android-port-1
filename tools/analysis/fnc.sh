#!/bin/bash
# fnc.sh <volcado_r.c> <nombre>...  -> funciones sin ruido de registros/vectores
f="$1"; shift
for n in "$@"; do py -3 -I "$(dirname "$0")/show_fn.py" "$f" "$n" 300; done | grep -vE '^\s+(auVar|uVar|local_|unaff_|extraout_|in_)[0-9a-zA-Z_]* *=|FloatVector|^\s+undefined|^\s+(float|int|uint|ID|SEL|char|bool|CGPoint|CGSize|CGRect|CCNode) \*?[a-zA-Z_0-9\*]+;|^$|Function Stack|^\{$|^\}$|_objc_msgSend_stret|^\s+(\}|else \{|\{)$' | sed -E 's/PTR_s_//g; s/_00[0-9a-f]{4}//g; s/\(ID\)PTR_//g' | cut -c1-175
