// Disassembly of the functions containing the given addresses.
// Usage (headless): -postScript DumpAsm.java <outFile> <addr> [<addr> ...]
//@category key2x

import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import java.io.*;

public class DumpAsm extends GhidraScript {
    @Override
    protected void run() throws Exception {
        String[] args = getScriptArgs();
        try (PrintWriter w = new PrintWriter(new File(args[0]))) {
            for (int i = 1; i < args.length; i++) {
                Function f = getFunctionContaining(toAddr(args[i]));
                if (f == null) { w.printf("%n===== %s: no function%n", args[i]); continue; }
                w.printf("%n===== %s @ %s  (%s)%n", f.getName(true), f.getEntryPoint(), f.getCallingConventionName());
                InstructionIterator it = currentProgram.getListing().getInstructions(f.getBody(), true);
                while (it.hasNext()) {
                    Instruction ins = it.next();
                    StringBuilder sb = new StringBuilder();
                    for (Reference r : ins.getReferencesFrom()) {
                        Symbol s = getSymbolAt(r.getToAddress());
                        if (s != null && !s.getName().startsWith("LAB_")) sb.append(" ; ").append(s.getName(true));
                    }
                    w.printf("  %s  %-40s%s%n", ins.getAddress(), ins.toString(), sb);
                }
            }
        }
    }
}
