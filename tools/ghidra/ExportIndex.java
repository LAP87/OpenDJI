// Export every function with a normalized decompiled-body hash.
// @category ZV900
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileOptions;
import ghidra.app.decompiler.DecompileResults;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.FunctionManager;

import java.io.BufferedWriter;
import java.io.File;
import java.io.FileWriter;
import java.io.PrintWriter;
import java.security.MessageDigest;

public class ExportIndex extends GhidraScript {

    private static String normalize(String s) {
        if (s == null) return "";
        // strip block and line comments
        s = s.replaceAll("(?s)/\\*.*?\\*/", " ");
        s = s.replaceAll("(?m)//.*$", " ");
        // collapse all whitespace
        s = s.replaceAll("\\s+", " ").trim();
        return s;
    }

    private static String sha256(String s) {
        try {
            MessageDigest md = MessageDigest.getInstance("SHA-256");
            byte[] d = md.digest(s.getBytes("UTF-8"));
            StringBuilder sb = new StringBuilder();
            for (byte b : d) sb.append(String.format("%02x", b));
            return sb.toString();
        } catch (Exception e) {
            return "";
        }
    }

    private static String csv(String s) {
        if (s == null) return "";
        if (s.contains(",") || s.contains("\"") || s.contains("\n")) {
            return "\"" + s.replace("\"", "\"\"") + "\"";
        }
        return s;
    }

    @Override
    public void run() throws Exception {
        String outDir = System.getenv("GHIDRA_INDEX_OUT");
        if (outDir == null || outDir.isEmpty()) {
            outDir = System.getProperty("user.home") + "/.opendji-safe/zv900/ghidra_index";
        }
        new File(outDir).mkdirs();

        String bin = currentProgram.getName();
        File out = new File(outDir, bin + ".csv");

        DecompInterface ifc = new DecompInterface();
        ifc.setOptions(new DecompileOptions());
        ifc.openProgram(currentProgram);

        PrintWriter w = new PrintWriter(new BufferedWriter(new FileWriter(out)));
        w.println("binary,addr,addr_hex,size,hash,name");

        int n = 0, fail = 0;
        FunctionManager fm = currentProgram.getFunctionManager();
        for (Function f : fm.getFunctions(true)) {
            String body = "";
            try {
                DecompileResults r = ifc.decompileFunction(f, 120, monitor);
                if (r != null && r.decompileCompleted() && r.getDecompiledFunction() != null) {
                    body = r.getDecompiledFunction().getC();
                } else {
                    fail++;
                }
            } catch (Exception e) {
                fail++;
            }
            String h = body.isEmpty() ? "" : sha256(normalize(body));
            w.println(csv(bin) + "," + f.getEntryPoint().getOffset() + ","
                    + f.getEntryPoint() + "," + f.getBody().getNumAddresses() + ","
                    + h + "," + csv(f.getName()));
            n++;
            if ((n % 500) == 0) {
                println(bin + ": " + n + " funktioner");
            }
        }
        w.close();
        ifc.dispose();
        println("ExportIndex: " + bin + " rows=" + n + " failures=" + fail + " -> " + out);
    }
}
