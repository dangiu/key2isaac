// 1. Functions referencing each given data address.  2. Every "PUSH -0x2" (controller id -2 = keyboard)
// with its function and the next CALL.
// Usage (headless): -postScript FindUses.java <outFile> <addr> [<addr> ...]
//@category key2x

import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.Reference;
import java.io.*;
import java.util.*;

public class FindUses extends GhidraScript {
    @Override
    protected void run() throws Exception {
        String[] args = getScriptArgs();
        try (PrintWriter w = new PrintWriter(new File(args[0]))) {
            for (int i = 1; i < args.length; i++) {
                Address a = toAddr(args[i]);
                w.printf("%n== refs to %s%n", a);
                for (Reference r : getReferencesTo(a)) {
                    Function f = getFunctionContaining(r.getFromAddress());
                    w.printf("  %s %s in %s%n", r.getFromAddress(), r.getReferenceType(), f == null ? "?" : f.getName() + " @ " + f.getEntryPoint());
                }
            }
            w.printf("%n== PUSH -0x2%n");
            InstructionIterator it = currentProgram.getListing().getInstructions(true);
            while (it.hasNext()) {
                Instruction ins = it.next();
                if (!ins.toString().equals("PUSH -0x2")) continue;
                Instruction n = ins.getNext();
                String call = "";
                for (int k = 0; k < 6 && n != null; k++, n = n.getNext())
                    if (n.getMnemonicString().equals("CALL")) { call = n.toString(); break; }
                Function f = getFunctionContaining(ins.getAddress());
                w.printf("  %s in %s : next %s%n", ins.getAddress(), f == null ? "?" : f.getName(), call);
            }
        }
    }
}
