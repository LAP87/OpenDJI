import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.mem.Memory;
import ghidra.program.model.listing.Function;

/** Seed Cortex-M vector table functions for a raw binary loaded at its flash base. */
public class CortexMVectors extends GhidraScript {
    @Override
    public void run() throws Exception {
        String[] args = getScriptArgs();
        long base = args.length > 0 ? Long.decode(args[0]) : 0x1000L;
        Address ba = currentProgram.getAddressFactory().getDefaultAddressSpace().getAddress(base);
        Memory mem = currentProgram.getMemory();
        Address end = ba.add(mem.getSize() - 1);
        int reset = mem.getInt(ba.add(4)) & ~1;
        addEntryPoint(toAddr(reset));
        int made = 0;
        for (int i = 1; i <= 63; i++) {
            long v = mem.getInt(ba.add(i * 4)) & 0xffffffffL;
            if ((v & 1) == 0) continue;
            Address a = toAddr(v & ~1L);
            if (a.compareTo(ba) < 0 || a.compareTo(end) > 0) continue;
            if (getFunctionAt(a) == null) {
                createFunction(a, "vector_" + i);
                made++;
            }
            disassemble(a);
        }
        println("CortexMVectors: base=0x" + Long.toHexString(base) + " reset=0x" + Integer.toHexString(reset) + " seeded=" + made);
    }
}
