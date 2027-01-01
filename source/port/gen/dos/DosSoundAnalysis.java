// Static analysis of a DOS sound driver (*SOUND.CVL). Uses only the isolated build/dos-sound-analysis projection.
// The program is the raw CVL file; this script replaces it by the MZ load module at 0000:0000 (the image's own
// segment values are relative to 0, so no relocation is applied) and disassembles from the driver's function table
// (word 30h = count, words from 32h = near offsets in the code segment, docs/dos/DRIVER.md 2).
//@category Civ1RE.DOS
import java.io.*;
import java.nio.file.*;
import java.util.*;
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.mem.*;

public class DosSoundAnalysis extends GhidraScript {
    private static int w(byte[] b, int o) { return (b[o] & 0xFF) | (b[o + 1] & 0xFF) << 8; }

    public void run() throws Exception {
        Path root = Path.of(getScriptArgs()[0]).toAbsolutePath().normalize();
        if (!root.toString().replace('\\', '/').endsWith("/claude/port/build/dos-sound-analysis"))
            throw new IllegalArgumentException("isolated DOS sound analysis directory required");
        Memory mem = currentProgram.getMemory();
        MemoryBlock raw = mem.getBlocks()[0];
        byte[] file = new byte[(int) raw.getSize()];
        raw.getBytes(raw.getStart(), file);
        if (w(file, 0) != 0x5A4D) throw new IllegalArgumentException("not an MZ file");
        int header = w(file, 8) * 16;
        int end = w(file, 4) * 512 - (w(file, 2) != 0 ? 512 - w(file, 2) : 0);
        byte[] image = Arrays.copyOfRange(file, header, end);
        for (MemoryBlock block : mem.getBlocks()) mem.removeBlock(block, monitor);
        MemoryBlock block = mem.createInitializedBlock("cvl", toAddr("0000:0000"),
            new ByteArrayInputStream(image), image.length, monitor, false);
        block.setRead(true); block.setWrite(true); block.setExecute(true);
        int codeEnd = w(image, 0x2A) * 16;
        int base = w(image, 0x2E), count = w(image, 0x30);
        String name = currentProgram.getName().replaceAll("(?i)\\.cvl$", "").toLowerCase();
        Path out = root.resolve(name);
        Files.createDirectories(out.resolve("decompiled"));
        for (int i = 0; i < count; i++) {
            Address a = toAddr(String.format("0000:%04x", w(image, 0x32 + 2 * i)));
            disassemble(a);
            if (getFunctionAt(a) == null) createFunction(a, "S" + i);
            else getFunctionAt(a).setName("S" + i + (getFunctionAt(a).getName().startsWith("S") ? "_" + getFunctionAt(a).getName() : ""), ghidra.program.model.symbol.SourceType.USER_DEFINED);
        }
        analyzeAll(currentProgram);
        // Near-pointer tables in the code segment: an indirect CALL/JMP word ptr CS:[BX + k] whose BX was bounded by a
        // CMP BX,n a few instructions before (S1's tune table, entries 0..n; BX = 2 * entry). Repeat until none is new.
        Set<Long> tables = new TreeSet<>();
        for (boolean grown = true; grown; ) {
            grown = false;
            InstructionIterator it = currentProgram.getListing().getInstructions(true);
            List<Instruction> all = new ArrayList<>();
            while (it.hasNext()) all.add(it.next());
            for (int k = 0; k < all.size(); k++) {
                java.util.regex.Matcher m = java.util.regex.Pattern
                    .compile("^(CALL|JMP) word ptr CS:\\[BX \\+ 0x([0-9a-f]+)\\]$").matcher(all.get(k).toString());
                if (!m.matches()) continue;
                long table = Long.parseLong(m.group(2), 16);
                int bound = -1;
                for (int j = k - 1; j >= Math.max(0, k - 8) && bound < 0; j--) {
                    java.util.regex.Matcher c = java.util.regex.Pattern.compile("^CMP BX,0x([0-9a-f]+)$").matcher(all.get(j).toString());
                    if (c.matches()) bound = Integer.parseInt(c.group(1), 16);
                }
                if (bound < 0 || !tables.add(table)) continue;
                println("DOS_SOUND_TABLE " + name + " cs:" + Long.toHexString(table) + " entries 0.." + bound);
                for (int e = 0; e <= bound; e++) {
                    Address a = toAddr(String.format("0000:%04x", w(image, (int) table + 2 * e)));
                    disassemble(a);
                    if (getFunctionAt(a) == null) createFunction(a, "T" + e);
                }
                grown = true;
            }
            if (grown) analyzeAll(currentProgram);
        }
        try (PrintWriter o = new PrintWriter(Files.newBufferedWriter(out.resolve("listing.txt")))) {
            o.println("; " + name + ": load module " + image.length + " bytes, code 0000.." + String.format("%04X", codeEnd)
                + ", slots " + base + ".." + (base + count - 1) + " (unreviewed Ghidra navigation)");
            InstructionIterator it = currentProgram.getListing().getInstructions(true);
            while (it.hasNext()) {
                Instruction i = it.next();
                Function f = getFunctionAt(i.getAddress());
                if (f != null) o.println("\n; ---- function " + f.getName() + " at " + i.getAddress());
                o.println(i.getAddress() + "  " + HexFormat.of().formatHex(i.getBytes()) + "  " + i);
            }
        }
        DecompInterface dec = new DecompInterface();
        dec.openProgram(currentProgram);
        try (PrintWriter o = new PrintWriter(Files.newBufferedWriter(out.resolve("functions.tsv")))) {
            o.println("entry\tname\tbytes\tdecompiled\tmessage");
            FunctionIterator fs = currentProgram.getFunctionManager().getFunctions(true);
            while (fs.hasNext()) {
                monitor.checkCancelled();
                Function f = fs.next();
                DecompileResults r = dec.decompileFunction(f, 30, monitor);
                boolean good = r.decompileCompleted() && r.getDecompiledFunction() != null;
                if (good) Files.writeString(out.resolve("decompiled").resolve(f.getEntryPoint().toString().replace(':', '_') + ".c"),
                    r.getDecompiledFunction().getC());
                o.println(f.getEntryPoint() + "\t" + f.getName() + "\t" + f.getBody().getNumAddresses() + "\t" + good + "\t"
                    + r.getErrorMessage().replace('\n', ' '));
            }
        } finally { dec.dispose(); }
        println("DOS_SOUND_EXPORT_COMPLETE " + name + " (unreviewed navigation, not recovered semantics)");
    }
}
