// Dumps everything Ghidra knows about Isaac's input classes into text files.
// Usage (headless): -postScript DumpInput.java <outDir>
//@category key2x

import ghidra.app.decompiler.*;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import ghidra.program.model.data.StringDataInstance;
import java.io.*;
import java.util.*;

public class DumpInput extends GhidraScript {
    private DecompInterface dec;
    private final Set<Address> done = new HashSet<>();

    private static final String[] CLASS_PATTERNS = { "InputDevice", "InputManager", "NetInputDevice" };
    private static final String[] STRING_PATTERNS = {
        "initalize new device", "Gamepad Connected", "Gamepad identified", "SetControllerId",
        "GetKeyboardDeviceId", "Assigning Player Color", "Menu Controller Init", "XInput",
        "inputconfigs", "KeyConfigs", "Controller Name", "Disconnected", "ControllerHotplug" };

    @Override
    protected void run() throws Exception {
        File out = new File(getScriptArgs()[0]);
        out.mkdirs();
        dec = new DecompInterface();
        dec.openProgram(currentProgram);

        // 1. Symbols in input-related namespaces (RTTI-named vftables, type descriptors, ...).
        List<Symbol> vftables = new ArrayList<>();
        try (PrintWriter w = new PrintWriter(new File(out, "symbols.txt"))) {
            SymbolIterator it = currentProgram.getSymbolTable().getAllSymbols(true);
            while (it.hasNext() && !monitor.isCancelled()) {
                Symbol s = it.next();
                String full = s.getName(true);
                if (!matches(full, CLASS_PATTERNS)) continue;
                w.printf("%s  %-10s %s%n", s.getAddress(), s.getSymbolType(), full);
                if (s.getName().contains("vftable")) vftables.add(s);
            }
        }

        // 2. Each vftable: entries, then decompiled entries; 3. functions that store the vftable (ctors/dtors).
        for (Symbol vt : vftables) {
            String cls = vt.getParentNamespace().getName(true).replaceAll("[^A-Za-z0-9_]", "_");
            try (PrintWriter w = new PrintWriter(new File(out, "vt_" + cls + "_" + vt.getAddress() + ".txt"))) {
                w.printf("== %s at %s%n%n", vt.getName(true), vt.getAddress());
                List<Function> entries = new ArrayList<>();
                Address a = vt.getAddress();
                for (int i = 0; i < 200; i++) {
                    long ptr = getInt(a) & 0xffffffffL;
                    Address target = toAddr(ptr);
                    Function f = getFunctionAt(target);
                    if (f == null) break;
                    w.printf("[%3d] +0x%03x  %s  %s%n", i, i * 4, target, f.getName(true));
                    entries.add(f);
                    a = a.add(4);
                    if (i > 0 && getSymbolAt(a) != null && getSymbolAt(a).getName().contains("vftable")) break;
                }
                w.println("\n== Functions that reference this vftable (constructors / destructors)");
                for (Reference r : getReferencesTo(vt.getAddress())) {
                    Function f = getFunctionContaining(r.getFromAddress());
                    if (f != null) { w.printf("  %s from %s%n", f.getName(true), r.getFromAddress()); }
                }
                for (Reference r : getReferencesTo(vt.getAddress())) {
                    Function f = getFunctionContaining(r.getFromAddress());
                    if (f != null) decompile(w, f, "ctor/dtor");
                }
                w.println("\n== Virtual methods");
                for (Function f : entries) decompile(w, f, "virtual");
            }
        }

        // 4. Functions using interesting log/config strings.
        done.clear();
        try (PrintWriter w = new PrintWriter(new File(out, "strings.txt"))) {
            for (Data d : currentProgram.getListing().getDefinedData(true)) {
                if (monitor.isCancelled()) break;
                if (!d.hasStringValue()) continue;
                String v = StringDataInstance.getStringDataInstance(d).getStringValue();
                if (v == null || !matches(v, STRING_PATTERNS)) continue;
                w.printf("%n######## \"%s\" at %s%n", v.trim(), d.getAddress());
                for (Reference r : getReferencesTo(d.getAddress())) {
                    Function f = getFunctionContaining(r.getFromAddress());
                    w.printf("  used by %s at %s%n", f == null ? "?" : f.getName(true), r.getFromAddress());
                    if (f != null) decompile(w, f, "uses string");
                }
            }
        }
        dec.dispose();
    }

    private boolean matches(String s, String[] patterns) {
        for (String p : patterns) if (s.contains(p)) return true;
        return false;
    }

    private void decompile(PrintWriter w, Function f, String why) {
        if (!done.add(f.getEntryPoint())) { w.printf("%n--- %s %s (already shown)%n", f.getName(true), f.getEntryPoint()); return; }
        DecompileResults res = dec.decompileFunction(f, 60, monitor);
        w.printf("%n--- [%s] %s @ %s%n", why, f.getName(true), f.getEntryPoint());
        if (res != null && res.decompileCompleted()) w.println(res.getDecompiledFunction().getC());
        else w.println("    (decompile failed)");
    }
}
