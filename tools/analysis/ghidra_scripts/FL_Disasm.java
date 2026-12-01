// Desensamblado de las funciones cuyo "namespace::nombre" cumple una regex, con las referencias de datos resueltas
// (constantes del pool literal como entero/float, y cadenas C). Solo lectura.
// Uso: -postScript FL_Disasm.java <salida.asm> <regex|@archivo> [max_funciones]
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.FunctionIterator;
import ghidra.program.model.listing.Instruction;
import ghidra.program.model.listing.InstructionIterator;
import ghidra.program.model.symbol.Reference;

import java.io.FileWriter;
import java.io.PrintWriter;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.util.regex.Pattern;

public class FL_Disasm extends GhidraScript {
    @Override
    public void run() throws Exception {
        String[] a = getScriptArgs();
        if (a.length < 2) { printerr("uso: FL_Disasm.java <salida> <regex|@archivo> [max]"); return; }
        String rx = a[1].startsWith("@")
                ? new String(java.nio.file.Files.readAllBytes(java.nio.file.Paths.get(a[1].substring(1))), "UTF-8").trim()
                : a[1];
        Pattern re = Pattern.compile(rx);
        int max = a.length > 2 ? Integer.parseInt(a[2]) : 50;
        int n = 0;
        try (PrintWriter w = new PrintWriter(new FileWriter(a[0]))) {
            FunctionIterator it = currentProgram.getFunctionManager().getFunctions(true);
            while (it.hasNext() && n < max) {
                Function f = it.next();
                String ns = f.getParentNamespace() == null ? "" : f.getParentNamespace().getName(true);
                String full = ns.isEmpty() ? f.getName() : ns + "::" + f.getName();
                if (!re.matcher(full).find()) continue;
                n++;
                w.println("// ==== " + f.getEntryPoint() + "  " + full + "  (" + f.getBody().getNumAddresses() + " bytes) ====");
                InstructionIterator ii = currentProgram.getListing().getInstructions(f.getBody(), true);
                while (ii.hasNext()) {
                    Instruction ins = ii.next();
                    StringBuilder sb = new StringBuilder();
                    sb.append(ins.getAddress()).append(": ").append(ins.toString());
                    for (Reference ref : ins.getReferencesFrom()) {
                        if (!ref.isMemoryReference() || ref.getReferenceType().isFlow()) continue;
                        Address to = ref.getToAddress();
                        try {
                            byte[] b = new byte[4];
                            currentProgram.getMemory().getBytes(to, b);
                            int i32 = ByteBuffer.wrap(b).order(ByteOrder.LITTLE_ENDIAN).getInt();
                            sb.append("   ; [").append(to).append("]=0x").append(String.format("%08x", i32))
                              .append(" f=").append(Float.intBitsToFloat(i32)).append(" i=").append(i32);
                            // si el valor apunta a una cadena C (nombre de selector/archivo), mostrarla
                            Address p = currentProgram.getAddressFactory().getDefaultAddressSpace().getAddress(i32 & 0xffffffffL);
                            ghidra.program.model.listing.Data d = currentProgram.getListing().getDataAt(p);
                            if (d != null && d.hasStringValue()) sb.append(" \"").append(d.getValue()).append("\"");
                        } catch (Exception e) { /* sin lectura: se omite */ }
                    }
                    w.println(sb);
                }
                w.println();
            }
        }
        println("FL_Disasm: " + n + " funciones -> " + a[0]);
    }
}
