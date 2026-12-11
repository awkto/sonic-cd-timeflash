package dev.awkto.timeflash;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.FileReader;
import java.io.InputStream;
import java.io.OutputStream;
import java.io.OutputStreamWriter;
import java.io.Writer;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;

/**
 * The 8 save slots, read and written the way the engine does it (engine/RSDKv3/TFFront.cpp: SlotRAM, SlotView, SideRead,
 * SideWrite, DeleteSlot), for the app's native slot screen. Plain Java (no Android classes) so that tests/check_native.sh can
 * run it on a build host against saves the engine wrote: {@code java SaveSlots.java <game folder>} prints the same lines as
 * the engine's RSDK_SLOT_DUMP=1, and the test compares them.
 *
 * SData.bin (or SGame.bin when there is no SData.bin) is SaveRAM: 0x2000 little-endian ints. Slot N is 8 ints (character, lives,
 * score, stage list position + 1, time stones, special stage position, score bonus, Metal Sonic projectors << 16 | Good Future
 * list) at (N - 1) * 8 for slots 1-4 and 4096 + (N - 5) * 8 for slots 5-8. TimeFlashSaves.ini next to it has the TimeFlash fields.
 * Only written while the game is not running (the game runs in its own process, which has ended when this screen shows).
 */
public final class SaveSlots {
    public static final int SLOTS = 8;
    static final int SAVEDATA_SIZE = 0x2000;
    /** engine ids (TFGameMode): 0 original, 1 classic, 2 modern, 3 free, 4 rings, 5 future (Good Future only, #74), 6 past, 7 present, 8 badfuture (#79) */
    static final String[] ENGINE_MODES = { "original", "classic", "modern", "free", "rings", "future", "past", "present", "badfuture" };
    public static final String[] ZONES = { "Palmtree Panic", "Collision Chaos", "Tidal Tempest", "Quartz Quadrant", "Wacky Workbench",
                                           "Stardust Speedway", "Metallic Madness" };

    public static final class Slot {
        public int index;
        public boolean used;
        public int zone, act; // zone 0-6, act 1-3; zone -1 = game complete
        public boolean special;
        public int stones, stoneBits;
        public int[] goodZones = new int[7]; // 0 none, 1 one act, 2 both acts
        public int goodCount;
        public int lives, score, secs;
        public String mode = null; // rings / free / modern / classic / debug, null = not set (a save from the original menus)
        public boolean completed;   // the ending was reached once
        public boolean noBoss, noFlightAssist; // #73 rules of the slot: no act 3 / boss (#75), sidekick flight assist off (#76)
        public int player;          // 0 Sonic, 1 Tails (the save's own character)
        public int period;          // the last time period played (0 Present, 1 Past, 2 Good Future, 3 Bad Future)

        public String title() {
            if (!used) return "Empty";
            if (zone < 0) return "Game complete";
            return ZONES[zone] + " " + act;
        }
    }

    private static final class Side {
        String mode;
        int done, playSecs, period;
        int noBoss, noFlightAssist;
        long saved;
    }

    private final File dir;
    private final int[] ram = new int[SAVEDATA_SIZE];
    private final Side[] side = new Side[SLOTS + 1];
    private File ramFile;
    public int lastSlot;

    private SaveSlots(File dir) { this.dir = dir; }

    public static SaveSlots read(File gameDir) {
        SaveSlots s = new SaveSlots(gameDir);
        s.load();
        return s;
    }

    private static int base(int slot) { return slot <= 4 ? (slot - 1) * 8 : 4096 + (slot - 5) * 8; }

    /** the 2011 game's own unlock (SaveRAM[36], set when the game is finished): Tails can be picked for a new game */
    public boolean tailsUnlocked() { return ram[36] != 0; }

    private boolean used(int slot) { return slot >= 1 && slot <= SLOTS && ram[base(slot) + 3] > 0; }

    private void load() {
        for (int i = 0; i <= SLOTS; i++) side[i] = new Side();
        File d = new File(dir, "SData.bin"), g = new File(dir, "SGame.bin");
        ramFile = d.isFile() ? d : g.isFile() ? g : d;
        if (ramFile.isFile()) {
            byte[] b = new byte[SAVEDATA_SIZE * 4];
            int n = 0;
            try (InputStream in = new FileInputStream(ramFile)) {
                int r;
                while (n < b.length && (r = in.read(b, n, b.length - n)) > 0) n += r;
            } catch (Exception ignored) {}
            ByteBuffer bb = ByteBuffer.wrap(b, 0, n - n % 4).order(ByteOrder.LITTLE_ENDIAN);
            for (int i = 0; bb.remaining() >= 4; i++) ram[i] = bb.getInt();
        }
        File ini = new File(dir, "TimeFlashSaves.ini");
        if (!ini.isFile()) return;
        try (BufferedReader r = new BufferedReader(new FileReader(ini))) {
            String line;
            int sec = 0;
            while ((line = r.readLine()) != null) {
                line = line.trim();
                if (line.isEmpty() || line.startsWith(";") || line.startsWith("#")) continue;
                if (line.startsWith("[")) {
                    sec = 0;
                    if (line.startsWith("[Slot") && line.endsWith("]")) {
                        try {
                            int n = Integer.parseInt(line.substring(5, line.length() - 1));
                            if (n >= 1 && n <= SLOTS) sec = n;
                        } catch (NumberFormatException ignored) {}
                    }
                    continue;
                }
                int eq = line.indexOf('=');
                if (eq <= 0) continue;
                String k = line.substring(0, eq), v = line.substring(eq + 1).trim();
                if (sec == 0) {
                    if (k.equals("LastSlot")) lastSlot = atoi(v);
                    continue;
                }
                Side s = side[sec];
                switch (k) {
                    case "Mode": s.mode = modeName(v); break;
                    case "NoBoss": s.noBoss = atoi(v) != 0 ? 1 : 0; break;
                    case "NoFlightAssist": s.noFlightAssist = atoi(v) != 0 ? 1 : 0; break;
                    case "PlayTime": s.playSecs = atoi(v); break;
                    case "LastPeriod": s.period = atoi(v); break;
                    case "LastSaved": s.saved = atol(v); break;
                    case "Completed": s.done = atoi(v) != 0 ? 1 : 0; break;
                }
            }
        } catch (Exception ignored) {}
        if (lastSlot < 0 || lastSlot > SLOTS) lastSlot = 0;
    }

    /** TF_GameModeFromName: a name (any case), "debug" / "vanilla" = original (the old names), or an engine id; null = not a mode */
    static String modeName(String v) {
        if (v == null || v.isEmpty()) return null;
        for (String m : ENGINE_MODES) if (m.equalsIgnoreCase(v)) return m;
        if (v.equalsIgnoreCase("debug") || v.equalsIgnoreCase("vanilla")) return "original";
        if (v.equalsIgnoreCase("goodfuture") || v.equalsIgnoreCase("good")) return "future"; // #79
        if (v.equalsIgnoreCase("bad")) return "badfuture";
        if (Character.isDigit(v.charAt(0))) {
            int n = atoi(v);
            if (n < ENGINE_MODES.length) return ENGINE_MODES[n];
        }
        return null;
    }

    private static int atoi(String v) {
        int i = 0, sign = 1, n = 0;
        v = v.trim();
        if (i < v.length() && (v.charAt(i) == '-' || v.charAt(i) == '+')) sign = v.charAt(i++) == '-' ? -1 : 1;
        while (i < v.length() && Character.isDigit(v.charAt(i))) n = n * 10 + (v.charAt(i++) - '0');
        return sign * n;
    }

    private static long atol(String v) {
        try { return Long.parseLong(v.trim()); } catch (Exception e) { return 0; }
    }

    /** SlotView */
    public Slot slot(int n) {
        Slot v = new Slot();
        v.index = n;
        if (!used(n)) return v;
        int b = base(n);
        v.used = true;
        int pos = ram[b + 3] - 1;
        if (pos >= 80) {
            v.special = true;
            pos -= 80;
        }
        if (pos < 0) pos = 0;
        if (pos >= 70) v.zone = -1;
        else {
            v.zone = pos / 10;
            v.act = (pos % 10) / 4 + 1;
        }
        v.stoneBits = ram[b + 4] & 0x7F;
        for (int i = 0; i < 7; i++) v.stones += (v.stoneBits >> i) & 1;
        int gf = ram[b + 7] & 0xFFFF;
        for (int z = 0; z < 7; z++) {
            v.goodZones[z] = ((gf >> (z * 2)) & 1) + ((gf >> (z * 2 + 1)) & 1);
            if (v.goodZones[z] == 2) v.goodCount++;
        }
        v.lives = ram[b + 1];
        v.player = ram[b] == 1 ? 1 : 0;
        v.period = side[n].period >= 0 && side[n].period <= 3 ? side[n].period : 0;
        v.score = ram[b + 2];
        v.secs = side[n].playSecs;
        v.mode = side[n].mode;
        v.completed = side[n].done != 0 || v.zone < 0;
        v.noBoss = side[n].noBoss != 0;
        v.noFlightAssist = side[n].noFlightAssist != 0;
        return v;
    }

    /** DeleteSlot: the slot's 8 ints as an unused slot, its sidecar section dropped */
    public boolean delete(int n) {
        int b = base(n);
        ram[b] = 0;
        ram[b + 1] = 3;
        for (int i = 2; i < 8; i++) ram[b + i] = 0;
        side[n] = new Side();
        if (lastSlot == n) lastSlot = 0;
        return writeRam() && writeSide();
    }

    /** Load game > Change mode */
    public boolean setMode(int n, String mode) {
        if (!used(n)) return false;
        side[n].mode = modeName(mode);
        return writeSide();
    }

    /** Load game > Rules (#73): No boss, Sidekick flight assist off for the slot; the engine reads them from the sidecar when the slot starts */
    public boolean setRules(int n, boolean noBoss, boolean noFlightAssist) {
        if (!used(n)) return false;
        side[n].noBoss = noBoss ? 1 : 0;
        side[n].noFlightAssist = noFlightAssist ? 1 : 0;
        return writeSide();
    }

    private boolean writeRam() {
        ByteBuffer bb = ByteBuffer.allocate(SAVEDATA_SIZE * 4).order(ByteOrder.LITTLE_ENDIAN);
        for (int v : ram) bb.putInt(v);
        return replace(ramFile, bb.array());
    }

    /** SideWrite */
    private boolean writeSide() {
        StringBuilder f = new StringBuilder();
        f.append("; TimeFlash save slots (#36): the TimeFlash fields of the game's own save slots in SData.bin.\n");
        f.append("; Mode = the play mode the save is locked to, PlayTime in seconds, LastPeriod 0 Present 1 Past 2 Good 3 Bad Future,\n");
        f.append("; Completed=1 once the ending was reached in the slot. NoBoss=1 / NoFlightAssist=1 (#73): the slot's rules (no act 3 boss, sidekick flight assist off).\n");
        f.append("[Front]\nLastSlot=").append(lastSlot).append("\nVersion=1\n");
        for (int s = 1; s <= SLOTS; s++) {
            if (!used(s)) continue;
            Side d = side[s];
            f.append("[Slot").append(s).append("]\n");
            if (d.mode != null) f.append("Mode=").append(d.mode).append('\n');
            if (d.noBoss != 0) f.append("NoBoss=1\n");
            if (d.noFlightAssist != 0) f.append("NoFlightAssist=1\n");
            f.append("PlayTime=").append(d.playSecs).append("\nLastPeriod=").append(d.period).append("\nLastSaved=").append(d.saved).append('\n');
            if (d.done != 0) f.append("Completed=1\n");
        }
        return replace(new File(dir, "TimeFlashSaves.ini"), f.toString().getBytes(StandardCharsets.UTF_8));
    }

    private static boolean replace(File f, byte[] data) {
        File tmp = new File(f.getPath() + ".tmp");
        try (OutputStream o = new FileOutputStream(tmp)) {
            o.write(data);
        } catch (Exception e) {
            tmp.delete();
            return false;
        }
        return tmp.renameTo(f);
    }

    /** the engine's RSDK_SLOT_DUMP lines (TFFront.cpp SlotDump), without the "TF: " prefix */
    public String dump() {
        StringBuilder o = new StringBuilder("slots last=" + lastSlot + "\n");
        for (int s = 1; s <= SLOTS; s++) {
            Slot v = slot(s);
            if (!v.used) {
                o.append("slot ").append(s).append(" empty\n");
                continue;
            }
            StringBuilder good = new StringBuilder();
            for (int z : v.goodZones) good.append(z);
            o.append("slot ").append(s).append(" zone=").append(v.zone).append(" act=").append(v.act).append(" special=").append(v.special ? 1 : 0)
             .append(" stones=").append(v.stones).append(" bits=").append(v.stoneBits).append(" good=").append(good).append(" goodCount=")
             .append(v.goodCount).append(" lives=").append(v.lives).append(" score=").append(v.score).append(" secs=").append(v.secs)
             .append(" mode=").append(v.mode != null ? v.mode : "none").append(" done=").append(v.completed ? 1 : 0).append(" noboss=").append(v.noBoss ? 1 : 0).append(" noflightassist=").append(v.noFlightAssist ? 1 : 0).append('\n');
        }
        return o.toString();
    }

    /**
     * Test entry (tests/check_native.sh): {@code java SaveSlots.java <dir>} prints dump(); {@code ... <dir> delete N} and
     * {@code ... <dir> mode N <mode>} and {@code ... <dir> rules N <noBoss 0|1> <noFlightAssist 0|1>} do what the slot screen's Delete / Change mode / Rules do.
     */
    public static void main(String[] a) throws Exception {
        SaveSlots s = read(new File(a[0]));
        if (a.length >= 3 && a[1].equals("delete")) System.out.println(s.delete(Integer.parseInt(a[2])) ? "deleted" : "FAILED");
        else if (a.length >= 5 && a[1].equals("rules")) System.out.println(s.setRules(Integer.parseInt(a[2]), a[3].equals("1"), a[4].equals("1")) ? "rules set" : "FAILED");
        else if (a.length >= 4 && a[1].equals("mode")) System.out.println(s.setMode(Integer.parseInt(a[2]), a[3]) ? "mode set" : "FAILED");
        else {
            Writer w = new OutputStreamWriter(System.out, StandardCharsets.UTF_8);
            w.write(s.dump());
            w.flush();
        }
    }
}
