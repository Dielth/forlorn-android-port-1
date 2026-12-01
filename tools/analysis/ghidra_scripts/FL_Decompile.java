// Decompila las funciones cuyo "namespace::nombre" cumple una expresion regular y las vuelca a un archivo de texto.
// Uso: -postScript FL_Decompile.java <salida.c> <regex> [max_funciones]
// Solo lectura: no modifica el proyecto (usar con -readOnly).
import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileResults;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.FunctionIterator;

import java.io.FileWriter;
import java.io.PrintWriter;
import java.util.regex.Pattern;

public class FL_Decompile extends GhidraScript {
    private static final Pattern DAT = Pattern.compile("DAT_([0-9a-fA-F]{8})");

    @Override
    public void run() throws Exception {
        String[] a = getScriptArgs();
        if (a.length < 2) { printerr("uso: FL_Decompile.java <salida> <regex> [max]"); return; }
        String out = a[0];
        // "@ruta": el patron se lee de un archivo (evita problemas de comillas en la shell)
        String rx = a[1].startsWith("@")
                ? new String(java.nio.file.Files.readAllBytes(java.nio.file.Paths.get(a[1].substring(1))), "UTF-8").trim()
                : a[1];
        Pattern re = Pattern.compile(rx);
        int max = a.length > 2 ? Integer.parseInt(a[2]) : 400;

        DecompInterface di = new DecompInterface();
        di.openProgram(currentProgram);
        int done = 0, failed = 0, matched = 0;
        try (PrintWriter w = new PrintWriter(new FileWriter(out))) {
            FunctionIterator it = currentProgram.getFunctionManager().getFunctions(true);
            while (it.hasNext() && done < max) {
                Function f = it.next();
                String ns = f.getParentNamespace() == null ? "" : f.getParentNamespace().getName(true);
                String full = ns.isEmpty() ? f.getName() : ns + "::" + f.getName();
                if (!re.matcher(full).find()) continue;
                matched++;
                DecompileResults r = di.decompileFunction(f, 60, monitor);
                w.println("// ==== " + f.getEntryPoint() + "  " + full + "  (" + f.getBody().getNumAddresses() + " bytes) ====");
                if (r != null && r.decompileCompleted() && r.getDecompiledFunction() != null) {
                    String c = r.getDecompiledFunction().getC();
                    w.println(c);
                    // valores de las constantes literales (DAT_xxxxxxxx): entero, float y doble, little endian
                    java.util.LinkedHashSet<String> seen = new java.util.LinkedHashSet<>();
                    java.util.regex.Matcher m = DAT.matcher(c);
                    while (m.find()) seen.add(m.group(1));
                    if (!seen.isEmpty()) {
                        w.println("/* ---- constantes (DAT_) de " + full + " ---- */");
                        for (String hex : seen) {
                            try {
                                ghidra.program.model.address.Address ad = currentProgram.getAddressFactory().getDefaultAddressSpace()
                                        .getAddress(Long.parseLong(hex, 16));
                                byte[] b = new byte[8];
                                currentProgram.getMemory().getBytes(ad, b);
                                java.nio.ByteBuffer bb = java.nio.ByteBuffer.wrap(b).order(java.nio.ByteOrder.LITTLE_ENDIAN);
                                int i32 = bb.getInt(0);
                                long i64 = bb.getLong(0);
                                w.printf("// DAT_%s: i32=%d (0x%08x)  f32=%s  |  f64=%s%n", hex, i32, i32,
                                        Float.toString(Float.intBitsToFloat(i32)), Double.toString(Double.longBitsToDouble(i64)));
                            } catch (Exception e) {
                                w.println("// DAT_" + hex + ": no legible (" + e.getMessage() + ")");
                            }
                        }
                    }
                    done++;
                } else {
                    w.println("// FALLO al decompilar: " + (r == null ? "sin resultado" : r.getErrorMessage()));
                    failed++;
                }
            }
        }
        di.dispose();
        println("FL_Decompile: coinciden=" + matched + " decompiladas=" + done + " fallidas=" + failed + " -> " + out);
    }
}
