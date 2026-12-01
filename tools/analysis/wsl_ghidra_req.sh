#!/bin/bash
cd ~/tools/ghidra_12.2_PUBLIC || exit 1
echo "--- Ghidra/application.properties (java) ---"
grep -i "java" Ghidra/application.properties
echo "--- support/launch.properties (java/jdk) ---"
grep -i -E "java|jdk" support/launch.properties | head -8
echo "--- launch.sh: comprobacion de version ---"
grep -n -i -E "java.min|java.max|JAVA_VERSION|unsupported|COMPAT" support/launch.sh | head -12
echo "--- raiz del zip ---"
ls | head -20
echo "--- docs ---"
ls docs 2>/dev/null | head -12
echo "--- GettingStarted: menciones a JDK ---"
grep -rhi -E "JDK[ -]?[0-9]+" docs/GettingStarted.md README.md 2>/dev/null | head -6
echo "--- JDKs presentes en WSL ---"
ls -d ~/tools/jdk* 2>/dev/null
