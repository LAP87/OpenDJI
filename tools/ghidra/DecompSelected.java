import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileResults;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.FunctionIterator;

import java.io.File;
import java.io.PrintWriter;
import java.util.regex.Pattern;

/**
 * Decompile functions whose name matches a regex (or "all") into
 * $GHIDRA_OUT/<program>.selected.c.
 *
 * Script args: <regex> [maxFunctions]
 * Example:     duss_hal_display_.*  40
 */
public class DecompSelected extends GhidraScript {
    @Override
    public void run() throws Exception {
        String[] args = getScriptArgs();
        String regex = args.length > 0 ? args[0] : ".*";
        int max = args.length > 1 ? Integer.parseInt(args[1]) : 200;
        Pattern pat = Pattern.compile(regex);

        String outDir = System.getenv("GHIDRA_OUT");
        if (outDir == null) outDir = ".";
        File dir = new File(outDir);
        dir.mkdirs();
        File out = new File(dir, currentProgram.getName() + ".selected.c");

        DecompInterface ifc = new DecompInterface();
        ifc.openProgram(currentProgram);

        int n = 0;
        try (PrintWriter pw = new PrintWriter(out)) {
            pw.println("// program=" + currentProgram.getName());
            pw.println("// regex=" + regex);
            FunctionIterator it = currentProgram.getFunctionManager().getFunctions(true);
            while (it.hasNext() && n < max) {
                Function f = it.next();
                if (!pat.matcher(f.getName()).find()) continue;
                DecompileResults res = ifc.decompileFunction(f, 60, monitor);
                pw.println();
                pw.println("// ---- " + f.getName() + " @ " + f.getEntryPoint());
                if (res != null && res.decompileCompleted()) {
                    pw.println(res.getDecompiledFunction().getC());
                } else {
                    pw.println("// decompile failed: " + (res == null ? "null" : res.getErrorMessage()));
                }
                n++;
            }
            pw.println();
            pw.println("// total=" + n);
        } finally {
            ifc.dispose();
        }
        println("DecompSelected: wrote " + n + " functions to " + out);
    }
}
