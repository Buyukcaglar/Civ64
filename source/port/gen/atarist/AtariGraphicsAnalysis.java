// Static Atari HUNK analysis. Uses only the isolated build/atarist-analysis projection.
//@category Civ1RE.Atari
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

public class AtariGraphicsAnalysis extends GhidraScript {
    public void run() throws Exception {
        Path root = Path.of(getScriptArgs()[0]).toAbsolutePath().normalize();
        if (!root.toString().replace('\\','/').endsWith("/claude/port/build/atarist-analysis"))
            throw new IllegalArgumentException("isolated Atari analysis directory required");
        JsonObject model = JsonParser.parseString(Files.readString(root.resolve("program.json"))).getAsJsonObject();
        Memory mem = currentProgram.getMemory();
        for (MemoryBlock block : mem.getBlocks()) mem.removeBlock(block, monitor);
        long base=model.get("base").getAsLong();
        byte[] bytes=Files.readAllBytes(root.resolve("program.bin"));
        int code=model.get("text").getAsInt(), data=model.get("data").getAsInt(), bss=model.get("bss").getAsInt();
        MemoryBlock text=mem.createInitializedBlock("atari_text",toAddr(base),new ByteArrayInputStream(bytes,0,code),code,monitor,false);
        text.setExecute(true);
        mem.createInitializedBlock("atari_data",toAddr(base+code),new ByteArrayInputStream(bytes,code,data),data,monitor,false);
        mem.createUninitializedBlock("atari_bss",toAddr(base+code+data),bss,false);
        for(JsonElement item:model.getAsJsonArray("symbols")) {
            JsonObject s=item.getAsJsonObject();
            long offset=s.get("offset").getAsLong();
            int kind=s.get("kind").getAsInt();
            String name=s.get("name").getAsString().replace('@','_').replace('.','_');
            if((kind&0x200)!=0 && offset<code && (offset&1)==0) {
                Address a=toAddr(base+offset);disassemble(a);
                if(getFunctionAt(a)==null)createFunction(a,name);
                else createLabel(a,name,true);
            } else if((kind&0x500)!=0 && offset<code+data+bss)createLabel(toAddr(base+offset),name,true);
        }
        disassemble(toAddr(base));createFunction(toAddr(base),"atari_entry");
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
                if (++count % 100 == 0) println("ATARI_STATIC_FUNCTIONS " + count);
            }
        } finally { decompiler.dispose(); }
        println("ATARI_STATIC_EXPORT_COMPLETE (unreviewed navigation, not recovered semantics)");
    }
}
