// Calls whose pushed arguments include both -2 (keyboard controller id) and a given action number.
// Usage: -postScript FindPushPairs.java <outFile> <action> [<action> ...]
//@category key2x

import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.*;
import java.io.*;
import java.util.*;

public class FindPushPairs extends GhidraScript {
    @Override
    protected void run() throws Exception {
        String[] args = getScriptArgs();
        Set<String> actions = new HashSet<>();
        for (int i = 1; i < args.length; i++) actions.add("PUSH 0x" + Integer.toHexString(Integer.parseInt(args[i])));
        try (PrintWriter w = new PrintWriter(new File(args[0]))) {
            InstructionIterator it = currentProgram.getListing().getInstructions(true);
            Deque<Instruction> window = new ArrayDeque<>();
            while (it.hasNext()) {
                Instruction ins = it.next();
                if (ins.getMnemonicString().equals("CALL")) {
                    boolean kb = false; String act = null;
                    for (Instruction p : window) {
                        String s = p.toString();
                        if (s.equals("PUSH -0x2")) kb = true;
                        if (actions.contains(s)) act = s;
                    }
                    if (kb && act != null) {
                        Function f = getFunctionContaining(ins.getAddress());
                        StringBuilder sb = new StringBuilder();
                        for (Instruction p : window) sb.append(p).append(" | ");
                        w.printf("%s in %s: %s %s%n", ins.getAddress(), f == null ? "?" : f.getName() + "@" + f.getEntryPoint(), sb, ins);
                    }
                    window.clear();
                    continue;
                }
                window.addLast(ins);
                if (window.size() > 6) window.removeFirst();
            }
        }
    }
}
