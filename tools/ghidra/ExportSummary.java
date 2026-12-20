import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileResults;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.FunctionManager;
import ghidra.program.model.listing.Data;
import ghidra.program.model.listing.FunctionIterator;
import ghidra.program.model.listing.Listing;
import ghidra.program.model.symbol.Symbol;
import ghidra.program.model.symbol.SymbolIterator;

import java.io.File;
import java.io.PrintWriter;
import java.util.ArrayList;
import java.util.List;

public class ExportSummary extends GhidraScript {
    private static final String[] KEYS = {
        "main", "entry", "sdr", "duss", "amt", "popen", "system", "usb", "fastboot",
        "brload", "secure", "debug", "cmd", "shell", "log_export", "tune", "iq",
        "rf", "dsp", "rta7", "sparrow", "pigeon", "blackbox", "firmware", "verify",
        "crypto", "gpio", "i2c", "spi", "icc", "uart", "boot", "flash", "partition",
        "md_upgrade", "param", "route", "host", "channel", "dump", "scan", "calib"
    };

    private static boolean interesting(String name) {
        String n = name.toLowerCase();
        for (String k : KEYS) {
            if (n.contains(k)) return true;
        }
        return false;
    }

    private static String safe(String s) {
        return s.replaceAll("[^A-Za-z0-9._-]", "_");
    }

    @Override
    public void run() throws Exception {
        String outDir = System.getenv("GHIDRA_OUT");
        if (outDir == null || outDir.isEmpty()) {
            outDir = System.getProperty("java.io.tmpdir") + "/opendji-ghidra-out";
        }
        File dir = new File(outDir);
        dir.mkdirs();
        String name = safe(currentProgram.getName());
        File summary = new File(dir, name + ".summary.txt");
        File decomp = new File(dir, name + ".decomp.c");
        try (PrintWriter w = new PrintWriter(summary, "UTF-8")) {
            w.println("program=" + currentProgram.getName());
            w.println("language=" + currentProgram.getLanguageID());
            w.println("imageBase=" + currentProgram.getImageBase());
            w.println("executable=" + currentProgram.getExecutablePath());
            FunctionManager fm = currentProgram.getFunctionManager();
            w.println("functions=" + fm.getFunctionCount());
            w.println("--- functions ---");
            FunctionIterator fit = fm.getFunctions(true);
            while (fit.hasNext()) {
                Function f = fit.next();
                w.printf("%s\t%s\t%d\t%s%n", f.getEntryPoint(), f.getName(),
                        f.getBody().getNumAddresses(), f.isThunk() ? "thunk" : "");
            }
            w.println("--- symbols ---");
            SymbolIterator sit = currentProgram.getSymbolTable().getAllSymbols(true);
            while (sit.hasNext()) {
                Symbol s = sit.next();
                w.printf("%s\t%s\t%s%n", s.getAddress(), s.getName(), s.getSymbolType());
            }
            w.println("--- strings ---");
            Listing listing = currentProgram.getListing();
            for (Data d : listing.getDefinedData(true)) {
                Object v = d.getValue();
                if (v instanceof String) {
                    String s = (String) v;
                    if (s.length() >= 4 && interesting(s)) {
                        w.printf("%s\t%s%n", d.getAddress(), s.replace("\n", "\\n"));
                    }
                }
            }
        }
        try (PrintWriter w = new PrintWriter(decomp, "UTF-8")) {
            DecompInterface ifc = new DecompInterface();
            ifc.openProgram(currentProgram);
            int count = 0;
            FunctionIterator fit = currentProgram.getFunctionManager().getFunctions(true);
            while (fit.hasNext() && count < 60) {
                Function f = fit.next();
                if (!interesting(f.getName()) && !f.isExternal()) {
                    if (count >= 10) continue;
                }
                try {
                    DecompileResults r = ifc.decompileFunction(f, 45, monitor);
                    if (r != null && r.decompileCompleted() && r.getDecompiledFunction() != null) {
                        w.println("// ===== " + f.getEntryPoint() + " " + f.getName() + " =====");
                        w.println(r.getDecompiledFunction().getC());
                        w.println();
                        count++;
                    }
                } catch (Exception e) {
                    w.println("// decompile failed: " + f.getEntryPoint() + " " + f.getName() + " " + e);
                }
            }
            ifc.dispose();
        }
        println("ExportSummary: " + currentProgram.getName() + " -> " + summary.getPath());
    }
}
