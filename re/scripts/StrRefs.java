// For each substring: the functions that use a matching string, and who calls those functions.
// Usage (headless): -postScript StrRefs.java <outFile> <substring> [<substring> ...]
//@category key2x

import ghidra.app.script.GhidraScript;
import ghidra.program.model.data.StringDataInstance;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.Reference;
import java.io.*;

public class StrRefs extends GhidraScript {
    @Override
    protected void run() throws Exception {
        String[] args = getScriptArgs();
        try (PrintWriter w = new PrintWriter(new File(args[0]))) {
            for (Data d : currentProgram.getListing().getDefinedData(true)) {
                if (!d.hasStringValue()) continue;
                String v = StringDataInstance.getStringDataInstance(d).getStringValue();
                if (v == null) continue;
                boolean hit = false;
                for (int i = 1; i < args.length; i++) if (v.contains(args[i])) hit = true;
                if (!hit) continue;
                w.printf("%n\"%s\" @ %s%n", v.trim(), d.getAddress());
                for (Reference r : getReferencesTo(d.getAddress())) {
                    Function f = getFunctionContaining(r.getFromAddress());
                    if (f == null) { w.printf("  (data ref %s)%n", r.getFromAddress()); continue; }
                    w.printf("  in %s @ %s (size %d)%n", f.getName(true), f.getEntryPoint(), f.getBody().getNumAddresses());
                    for (Reference c : getReferencesTo(f.getEntryPoint())) {
                        Function cf = getFunctionContaining(c.getFromAddress());
                        w.printf("      called from %s in %s%n", c.getFromAddress(),
                                 cf == null ? "(data)" : cf.getName(true) + " @ " + cf.getEntryPoint());
                    }
                }
            }
        }
    }
}
