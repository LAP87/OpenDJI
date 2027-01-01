import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import ghidra.program.model.symbol.Reference;
import ghidra.program.model.symbol.ReferenceManager;

/** Print references to each address given as a hex arg. */
public class Xrefs extends GhidraScript {
    @Override
    public void run() throws Exception {
        ReferenceManager rm = currentProgram.getReferenceManager();
        for (String s : getScriptArgs()) {
            Address a = toAddr(Long.decode(s));
            println("Xrefs to " + a + ":");
            for (Reference r : rm.getReferencesTo(a)) {
                Address from = r.getFromAddress();
                Function f = getFunctionContaining(from);
                println("  " + from + " (" + (f == null ? "?" : f.getName() + "@" + f.getEntryPoint()) + ") type=" + r.getReferenceType());
            }
        }
    }
}
