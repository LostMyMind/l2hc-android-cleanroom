package com.github.unidbg.l2hc;

import com.github.unidbg.AndroidEmulator;
import com.github.unidbg.Emulator;
import com.github.unidbg.Module;
import com.github.unidbg.Symbol;
import com.github.unidbg.arm.backend.Backend;
import com.github.unidbg.arm.backend.CodeHook;
import com.github.unidbg.arm.backend.UnHook;
import com.github.unidbg.arm.backend.Unicorn2Factory;
import com.github.unidbg.linux.android.AndroidEmulatorBuilder;
import com.github.unidbg.linux.android.AndroidResolver;
import com.github.unidbg.linux.android.dvm.AbstractJni;
import com.github.unidbg.memory.Memory;
import com.github.unidbg.pointer.UnidbgPointer;
import unicorn.Arm64Const;

import java.io.ByteArrayOutputStream;
import java.io.File;

/**
 * Dump the dynamic rough-search target in Huawei EncodeMDCT.
 * Machine code at 0x20300-0x20310:
 *   x19 = [x29,#-0x58]        (channel-state ptr, reload)
 *   w9  = [sp,#0x48]          (= [x19+0x4] saved at 0x201f0)
 *   w8  = [x19,#0xec]
 *   w8  = w8 + w9             (target)
 *   cmp w22, w8               (w22 = accumulated CountBitsRough)
 * We hook at 0x20310 and read X8=target, X22=bits, X19=chan ptr, then
 * read [x19+0xec], [x19+0x4], [x19+0x1012] (ch0 gain) from memory.
 * Usage: TargetProbe <so> <out.bin> <rate> <N> <frames> <mode>
 */
public class TargetProbe extends AbstractJni {
    private final AndroidEmulator emulator;
    private final Module module;
    private final UnidbgPointer buf, inPcm, outPcm;
    private long base;
    private int frame = 0, hits = 0;
    private static final int HOOK_OFF = 0x20310;
    private static int LIMIT = 40;

    public TargetProbe(String so) {
        emulator = AndroidEmulatorBuilder.for64Bit().setProcessName("com.h.target")
                .addBackendFactory(new Unicorn2Factory(true)).build();
        Memory m = emulator.getMemory();
        m.setLibraryResolver(new AndroidResolver(23));
        module = emulator.loadLibrary(new File(so), true);
        base = module.base;
        buf = m.malloc(0x20000, true).getPointer();
        inPcm = m.malloc(0x20000, true).getPointer();
        outPcm = m.malloc(0x20000, true).getPointer();
    }

    public void installHooks() {
        long addr = base + HOOK_OFF;
        emulator.getBackend().hook_add_new(new CodeHook() {
            @Override public void hook(Backend backend, long addr2, int size, Object userData) {
                try {
                    if (hits >= LIMIT) return;
                    Number nTarget = backend.reg_read(Arm64Const.UC_ARM64_REG_X8);
                    Number nBits   = backend.reg_read(Arm64Const.UC_ARM64_REG_X22);
                    Number nCh     = backend.reg_read(Arm64Const.UC_ARM64_REG_X19);
                    int target = (int) (nTarget.longValue() & 0xffffffffL);
                    int bits   = (int) (nBits.longValue() & 0xffffffffL);
                    long ch    = nCh.longValue();
                    int f_ec = (int) (UnidbgPointer.pointer(emulator, ch + 0xec).getInt(0) & 0xffffffffL);
                    int f_04 = (int) (UnidbgPointer.pointer(emulator, ch + 0x4).getShort(0) & 0xffff);
                    int f_1012 = (int) (UnidbgPointer.pointer(emulator, ch + 0x1012).getShort(0) & 0xffff);
                    System.out.println("TGT F" + frame + " #" + hits
                            + " target=" + target + " bits=" + bits
                            + " ch=0x" + Long.toHexString(ch - base)
                            + " [ec]=" + f_ec + " [04]=" + f_04 + " [1012]=" + f_1012);
                    hits++;
                } catch (Throwable t) { System.out.println("TGT_ERR=" + t); }
            }
            @Override public void onAttach(UnHook unHook) {}
            @Override public void detach() {}
        }, addr, addr, null);
    }

    static void put24(byte[] pcm, int i, int ch, int v) {
        int o = i * 6 + ch * 3;
        pcm[o] = (byte) v; pcm[o + 1] = (byte) (v >> 8); pcm[o + 2] = (byte) (v >> 16);
    }

    static void fill(String mode, int rate, int N, int f, byte[] pcm) {
        java.util.Random rnd = new java.util.Random(1 + f);
        double f1 = 440, f2 = 1200, a1 = 0.5, a2 = 0.3, r1 = 440, r2 = 1200, b1 = 0.5, b2 = 0.3;
        if ("sig2".equals(mode)) { f1 = 330; f2 = 2500; a1 = 0.4; a2 = 0.25; r1 = 660; r2 = 1800; b1 = 0.35; b2 = 0.2; }
        for (int i = 0; i < N; i++) {
            double t = (double) i / rate, sl, sr;
            if ("drum".equals(mode)) {
                double env = Math.pow(Math.max(0.0, Math.sin(2 * Math.PI * 2 * t)), 8.0);
                sl = Math.sin(2 * Math.PI * 60 * t) * env * 0.8 + Math.sin(2 * Math.PI * 1000 * t) * 0.15;
                sr = sl * 0.9;
            } else if ("noise".equals(mode)) {
                sl = (rnd.nextDouble() * 2 - 1) * 0.5; sr = (rnd.nextDouble() * 2 - 1) * 0.5;
            } else {
                sl = Math.sin(2 * Math.PI * f1 * t) * a1 + Math.sin(2 * Math.PI * f2 * t) * a2;
                sr = Math.cos(2 * Math.PI * r1 * t) * b1 + Math.cos(2 * Math.PI * r2 * t) * b2;
            }
            put24(pcm, i, 0, (int) (sl * 8388600.0));
            put24(pcm, i, 1, (int) (sr * 8388600.0));
        }
    }

    public void run(int rate, int N, int br, int frames, String outPath, String mode) throws Exception {
        UnidbgPointer p = (UnidbgPointer) buf.share(0);
        p.setInt(0, rate); p.setShort(4, (short) 24); p.setShort(6, (short) 2);
        p.setShort(8, (short) N); p.setShort(10, (short) br);
        Symbol gs = module.findSymbolByName("AudioL2hcEncGetSize", false);
        Symbol ini = module.findSymbolByName("AudioL2hcEncInit", false);
        Symbol sp = module.findSymbolByName("AudioL2hcEncSetParam", false);
        Symbol ap = module.findSymbolByName("AudioL2hcEncApply", false);
        UnidbgPointer zp = (UnidbgPointer) buf.share(0x100); gs.call(emulator, zp); int sz = zp.getInt(0);
        UnidbgPointer blk = emulator.getMemory().malloc((sz + 63) & ~63, true).getPointer();
        UnidbgPointer st = (UnidbgPointer) buf.share(0x200); ini.call(emulator, st, blk, sz);
        sp.call(emulator, st.getLong(0), p);
        long state = st.getLong(0);
        byte[] pcm = new byte[N * 2 * 3];
        UnidbgPointer io = (UnidbgPointer) buf.share(0x300);
        ByteArrayOutputStream all = new ByteArrayOutputStream();
        for (; frame < frames; frame++) {
            fill(mode, rate, N, frame, pcm);
            inPcm.write(0, pcm, 0, pcm.length);
            io.setLong(0, inPcm.peer); io.setInt(8, pcm.length);
            io.setLong(0x10, outPcm.peer); io.setInt(0x18, 0x10000);
            ap.call(emulator, state, io);
            int nb = io.getInt(0x18);
            byte[] out = new byte[nb]; outPcm.read(0, out, 0, nb); all.write(out);
        }
        java.io.FileOutputStream fos = new java.io.FileOutputStream(outPath); fos.write(all.toByteArray()); fos.close();
    }

    public static void main(String[] a) throws Exception {
        if (a.length > 6) LIMIT = Integer.parseInt(a[6]);
        TargetProbe h = new TargetProbe(a[0]);
        h.installHooks();
        String mode = a.length > 5 ? a[5] : "sig1";
        h.run(Integer.parseInt(a[2]), Integer.parseInt(a[3]), 320, Integer.parseInt(a[4]), a[1], mode);
        h.emulator.close();
    }
}
