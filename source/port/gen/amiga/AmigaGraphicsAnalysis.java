// Static Amiga HUNK analysis. Uses only the isolated build/amiga-analysis projection.
//@category Civ1RE.Amiga
import java.io.*;
import java.nio.file.*;
import java.util.*;
import com.google.gson.*;
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.mem.*;
import ghidra.program.model.symbol.*;

public class AmigaGraphicsAnalysis extends GhidraScript {
    public void run() throws Exception {
        Path root = Path.of(getScriptArgs()[0]).toAbsolutePath().normalize();
        if (!root.toString().replace('\\','/').endsWith("/claude/port/build/amiga-analysis"))
            throw new IllegalArgumentException("isolated Amiga analysis directory required");
        JsonObject model = JsonParser.parseString(Files.readString(root.resolve("hunks.json"))).getAsJsonObject();
        Memory mem = currentProgram.getMemory();
        for (MemoryBlock block : mem.getBlocks()) mem.removeBlock(block, monitor);
        Map<Integer, JsonObject> hunks = new HashMap<>();
        for (JsonElement item : model.getAsJsonArray("hunks")) {
            JsonObject h = item.getAsJsonObject();
            int index = h.get("index").getAsInt();
            hunks.put(index, h);
            byte[] bytes = Files.readAllBytes(root.resolve(h.get("path").getAsString()));
            if (bytes.length == 0) continue;
            MemoryBlock block = mem.createInitializedBlock("amiga_hunk_" + index,
                toAddr(h.get("base").getAsLong()), new ByteArrayInputStream(bytes), bytes.length, monitor, false);
            block.setRead(true); block.setWrite(true);
            block.setExecute(h.get("kind").getAsString().equals("code"));
        }
        Set<Long> entries = new TreeSet<>();
        entries.add(0x10000L);
        for (JsonElement item : model.getAsJsonArray("relocations")) {
            JsonObject r = item.getAsJsonObject();
            JsonObject target = hunks.get(r.get("target").getAsInt());
            long offset = r.get("addend").getAsLong();
            if (target.get("kind").getAsString().equals("code") && offset < target.get("size").getAsLong() && (offset & 1) == 0)
                entries.add(r.get("address").getAsLong());
        }
        for (long entry : entries) {
            monitor.checkCancelled();
            Address address = toAddr(entry);
            disassemble(address);
        }
        createFunction(toAddr(0x10000), "amiga_entry");
        analyzeAll(currentProgram);
        Path source = root.resolve("decompiled");
        Files.createDirectories(source);
        try (PrintWriter out = new PrintWriter(Files.newBufferedWriter(root.resolve("listing.txt")))) {
            InstructionIterator instructions = currentProgram.getListing().getInstructions(true);
            while (instructions.hasNext()) {
                Instruction i = instructions.next();
                out.println(i.getAddress() + " " + HexFormat.of().formatHex(i.getBytes()) + " " + i);
            }
        }
        DecompInterface decompiler = new DecompInterface();
        decompiler.openProgram(currentProgram);
        try (PrintWriter out = new PrintWriter(Files.newBufferedWriter(root.resolve("functions.tsv")))) {
            out.println("entry\tname\tbytes\tdecompiled\tmessage");
            FunctionIterator functions = currentProgram.getFunctionManager().getFunctions(true);
            int count = 0;
            while (functions.hasNext()) {
                monitor.checkCancelled();
                Function f = functions.next();
                DecompileResults result = decompiler.decompileFunction(f, 20, monitor);
                boolean good = result.decompileCompleted() && result.getDecompiledFunction() != null;
                if (good) Files.writeString(source.resolve(f.getEntryPoint().toString() + ".c"), result.getDecompiledFunction().getC());
                out.println(f.getEntryPoint() + "\t" + f.getName() + "\t" + f.getBody().getNumAddresses() + "\t" + good + "\t" + result.getErrorMessage().replace('\n', ' '));
                if (++count % 100 == 0) println("AMIGA_STATIC_FUNCTIONS " + count);
            }
        } finally { decompiler.dispose(); }
        println("AMIGA_STATIC_EXPORT_COMPLETE (unreviewed navigation, not recovered semantics)");
    }
}
