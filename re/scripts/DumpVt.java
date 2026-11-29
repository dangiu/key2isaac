// Lists vtable entries. Usage (headless): -postScript DumpVt.java <outFile> <vtAddr> <count> [<vtAddr> <count> ...]
//@category key2x

import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import ghidra.program.model.symbol.Reference;
import java.io.*;

public class DumpVt extends GhidraScript {
    @Override
    protected void run() throws Exception {
        String[] args = getScriptArgs();
        try (PrintWriter w = new PrintWriter(new File(args[0]))) {
            for (int i = 1; i + 1 < args.length; i += 2) {
                Address vt = toAddr(args[i]);
                int n = Integer.parseInt(args[i + 1]);
                w.printf("%n== vtable %s%n", vt);
                for (int k = 0; k < n; k++) {
                    Address t = toAddr(getInt(vt.add(4L * k)) & 0xffffffffL);
                    Function f = getFunctionAt(t);
                    w.printf("[%3d] +0x%03x  %s  %s%n", k, 4 * k, t, f == null ? "?" : f.getName(true));
                }
            }
        }
    }
}
