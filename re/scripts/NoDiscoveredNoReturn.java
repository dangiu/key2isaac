// Pre-script: Ghidra wrongly marks the game's logger as non-returning, which truncates every
// function that logs. Turn off the "discovered" heuristic (known library no-returns stay on).
//@category key2x
import ghidra.app.script.GhidraScript;
public class NoDiscoveredNoReturn extends GhidraScript {
    @Override protected void run() throws Exception {
        setAnalysisOption(currentProgram, "Non-Returning Functions - Discovered", "false");
        println("Non-Returning Functions - Discovered: off");
    }
}
