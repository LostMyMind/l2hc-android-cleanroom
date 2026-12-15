package com.github.unidbg.l2hc;

import com.github.unidbg.AndroidEmulator;
import com.github.unidbg.Emulator;
import com.github.unidbg.Module;
import com.github.unidbg.Symbol;
import com.github.unidbg.arm.backend.Unicorn2Factory;
import com.github.unidbg.linux.android.AndroidEmulatorBuilder;
import com.github.unidbg.linux.android.AndroidResolver;
import com.github.unidbg.linux.android.dvm.AbstractJni;
import com.github.unidbg.memory.Memory;
import com.github.unidbg.pointer.UnidbgPointer;

import java.io.ByteArrayOutputStream;
import java.io.File;

/**
 * Locate the machine code that writes the 96k frame-header gainfield
 * (gf = (ms<<4)|(gain+8)).  CodeHook at PackBits64 entry reads:
 *   X0 = value, X2 = bit length, X30 = caller return address.
 * It tracks the cumulative bit position (same convention as PsyChainProbe)
 * and prints every write in [PB_MIN, PB_MAX) with its caller offset, so we
 * can identify which function computes the signal-adaptive ms/global_gain.
 * Huawei so is read-only; no proprietary bytes are written to the repo.
 */
public class GfDecisionProbe extends AbstractJni {
    private final AndroidEmulator emulator;
    private final Module module;
    private final UnidbgPointer buf, inPcm, outPcm;
    private int frame = 0;
    private int packPos = 0;
    private static int PB_MIN = 1580, PB_MAX = 1640;
    private static boolean DIAG = false;
    private int hits = 0;
    private long base;

    public GfDecisionProbe(String so) {
        emulator = AndroidEmulatorBuilder.for64Bit().setProcessName("com.h.gfdec")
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
        Symbol pb = module.findSymbolByName("PackBits64", false);
        System.out.println("PACKBITS64 off=0x" + Long.toHexString(pb.getAddress() - base));
        com.github.unidbg.hook.hookzz.IHookZz hz = com.github.unidbg.hook.hookzz.HookZz.getInstance(emulator);
        hz.wrap(pb, new com.github.unidbg.hook.hookzz.WrapCallback<com.github.unidbg.hook.hookzz.HookZzArm64RegisterContext>() {
            @Override public void preCall(Emulator<?> e, com.github.unidbg.hook.hookzz.HookZzArm64RegisterContext c, com.github.unidbg.hook.hookzz.HookEntryInfo i) {
                long val = c.getLongArg(0);
                int len = c.getIntArg(2);
                long lr = c.getLR() - base;
                if (DIAG && hits < 12) { System.out.println("DIAG hit#" + hits + " len=" + len + " val=" + val + " caller=0x" + Long.toHexString(lr)); hits++; }
                if (len > 0 && len <= 32) {
                    long mask = (len == 32) ? 0xffffffffL : ((1L << len) - 1L);
                    int v = (int) (val & mask);
                    if (packPos >= PB_MIN && packPos < PB_MAX) {
                        System.out.println("F" + frame + " PB@" + packPos
                                + " len=" + len + " v=0x" + Integer.toHexString(v)
                                + " CALLER=0x" + Long.toHexString(lr));
                    }
                    packPos += len;
                }
            }
            @Override public void postCall(Emulator<?> e, com.github.unidbg.hook.hookzz.HookZzArm64RegisterContext c, com.github.unidbg.hook.hookzz.HookEntryInfo i) {}
        });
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
            packPos = 0;
            fill(mode, rate, N, frame, pcm);
            inPcm.write(0, pcm, 0, pcm.length);
            io.setLong(0, inPcm.peer); io.setInt(8, pcm.length);
            io.setLong(0x10, outPcm.peer); io.setInt(0x18, 0x10000);
            int rc = ap.call(emulator, state, io).intValue();
            int nb = io.getInt(0x18);
            byte[] out = new byte[nb]; outPcm.read(0, out, 0, nb); all.write(out);
            System.out.println("FRAMEBYTES#" + frame + " rc=" + rc + " bytes=" + nb + " packPos=" + packPos);
        }
        java.io.FileOutputStream fos = new java.io.FileOutputStream(outPath); fos.write(all.toByteArray()); fos.close();
    }

    public static void main(String[] a) throws Exception {
        if (a.length > 7) { PB_MIN = Integer.parseInt(a[6]); PB_MAX = Integer.parseInt(a[7]); }
        if (a.length > 8 && "diag".equals(a[8])) DIAG = true;
        GfDecisionProbe h = new GfDecisionProbe(a[0]);
        h.installHooks();
        String mode = a.length > 5 ? a[5] : "sig1";
        h.run(Integer.parseInt(a[2]), Integer.parseInt(a[3]), 320, Integer.parseInt(a[4]), a[1], mode);
        h.emulator.close();
    }
}
