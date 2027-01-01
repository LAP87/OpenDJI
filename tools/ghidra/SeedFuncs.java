import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;

/** Seed function starts from args (hex addresses). Disassemble and create each if missing. */
public class SeedFuncs extends GhidraScript {
    @Override
    public void run() throws Exception {
        for (String s : getScriptArgs()) {
            long v = Long.decode(s);
            Address a = toAddr(v & ~1L);
            if (getFunctionAt(a) == null) {
                if (getInstructionAt(a) == null) disassemble(a);
                createFunction(a, "seeded_" + Long.toHexString(v & ~1L));
                println("SeedFuncs: created " + a);
            } else {
                println("SeedFuncs: exists " + a + " " + getFunctionAt(a).getName());
            }
        }
    }
}
