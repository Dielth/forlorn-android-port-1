// Exporta la lista de funciones (direccion, tamano, nombre, espacio de nombres, firma) a un CSV.
// Uso: -postScript FL_ListFunctions.java <ruta_salida.csv>      (prefijo FL_ para no chocar con scripts de Ghidra)
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.FunctionIterator;

import java.io.FileWriter;
import java.io.PrintWriter;

public class FL_ListFunctions extends GhidraScript {
    @Override
    public void run() throws Exception {
        String[] args = getScriptArgs();
        String out = args.length > 0 ? args[0] : System.getProperty("user.home") + "/work/functions.csv";
        int n = 0;
        try (PrintWriter w = new PrintWriter(new FileWriter(out))) {
            w.println("address,size,name,namespace,signature");
            FunctionIterator it = currentProgram.getFunctionManager().getFunctions(true);
            while (it.hasNext()) {
                Function f = it.next();
                String ns = f.getParentNamespace() == null ? "" : f.getParentNamespace().getName(true);
                String sig = f.getPrototypeString(false, false);
                w.printf("%s,%d,\"%s\",\"%s\",\"%s\"%n", f.getEntryPoint(), f.getBody().getNumAddresses(),
                        f.getName().replace("\"", "'"), ns.replace("\"", "'"), sig.replace("\"", "'"));
                n++;
            }
        }
        println("FL_ListFunctions: " + n + " funciones -> " + out);
    }
}
