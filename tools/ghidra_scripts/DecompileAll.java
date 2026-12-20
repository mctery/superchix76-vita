// Writes the C of every function of the program to one file, in address order. Argument: the output file.
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.listing.*;
import java.io.*;
import java.util.*;
import java.util.concurrent.*;

public class DecompileAll extends GhidraScript {
    public void run() throws Exception {
        List<Function> functions = new ArrayList<>();
        for (Function f : currentProgram.getFunctionManager().getFunctions(true)) if (!f.isExternal() && !f.isThunk()) functions.add(f);
        String[] text = new String[functions.size()];
        int workers = 6;
        ExecutorService pool = Executors.newFixedThreadPool(workers);
        List<Future<?>> jobs = new ArrayList<>();
        for (int w = 0; w < workers; ++w) {
            final int first = w;
            jobs.add(pool.submit(() -> {
                DecompInterface d = new DecompInterface();
                d.openProgram(currentProgram);
                for (int i = first; i < functions.size(); i += workers) {
                    DecompileResults r = d.decompileFunction(functions.get(i), 60, monitor);
                    text[i] = r.decompileCompleted() ? r.getDecompiledFunction().getC() : "/* failed: " + r.getErrorMessage() + " */\n";
                }
                d.dispose();
            }));
        }
        for (Future<?> j : jobs) j.get();
        pool.shutdown();
        try (PrintWriter out = new PrintWriter(new FileWriter(getScriptArgs()[0]))) {
            for (int i = 0; i < text.length; ++i) out.println("// ==== " + functions.get(i).getEntryPoint() + " " + functions.get(i).getName() + "\n" + text[i]);
        }
        println("decompiled " + functions.size() + " functions");
    }
}
