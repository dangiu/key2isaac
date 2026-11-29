// Decompiles the given functions and lists their callers.
// Usage (headless): -postScript DumpFuncs.java <outFile> <addr> [<addr> ...]
//@category key2x

import ghidra.app.decompiler.*;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import ghidra.program.model.symbol.Reference;
import java.io.*;

public class DumpFuncs extends GhidraScript {
    @Override
    protected void run() throws Exception {
        String[] args = getScriptArgs();
        DecompInterface dec = new DecompInterface();
        dec.openProgram(currentProgram);
        try (PrintWriter w = new PrintWriter(new File(args[0]))) {
            for (int i = 1; i < args.length; i++) {
                Address a = toAddr(args[i]);
                Function f = getFunctionContaining(a);
                if (f == null) {
                    // Data: name the closest symbol at or before the address (e.g. which vftable).
                    ghidra.program.model.symbol.Symbol s = getSymbolAt(a);
                    if (s == null) s = getSymbolBefore(a);
                    w.printf("%n===== %s: data, %s + 0x%x%n", a, s == null ? "?" : s.getName(true),
                             s == null ? 0 : a.subtract(s.getAddress()));
                    for (Reference r : getReferencesTo(a)) {
                        Function c = getFunctionContaining(r.getFromAddress());
                        w.printf("  ref from %s in %s%n", r.getFromAddress(), c == null ? "(data)" : c.getName(true));
                    }
                    continue;
                }
                w.printf("%n===== %s @ %s  (size %d)%n", f.getName(true), f.getEntryPoint(), f.getBody().getNumAddresses());
                w.println("callers / references:");
                for (Reference r : getReferencesTo(f.getEntryPoint())) {
                    Function c = getFunctionContaining(r.getFromAddress());
                    w.printf("  %s  %s  in %s%n", r.getFromAddress(), r.getReferenceType(), c == null ? "(data)" : c.getName(true));
                }
                DecompileResults res = dec.decompileFunction(f, 120, monitor);
                w.println(res != null && res.decompileCompleted() ? res.getDecompiledFunction().getC() : "(decompile failed)");
            }
        }
        dec.dispose();
    }
}
