package com.github.unidbg.l2hc;

import com.github.unidbg.AndroidEmulator;
import com.github.unidbg.Emulator;
import com.github.unidbg.Module;
import com.github.unidbg.Symbol;
import com.github.unidbg.hook.hookzz.*;
import com.github.unidbg.linux.android.AndroidEmulatorBuilder;
import com.github.unidbg.linux.android.AndroidResolver;
import com.github.unidbg.linux.android.dvm.AbstractJni;
import com.github.unidbg.memory.Memory;
import com.github.unidbg.pointer.UnidbgPointer;

import java.io.ByteArrayOutputStream;
import java.io.File;

/**
 * Dump the Huawei psy/gain chain: CalcPsyScale -> CalcQuantScale ->
 * UpdatePsyQuantScaleQuater.  Used to reverse the signal-adaptive BD/QS
 * computation for 96k real-program audio.  Huawei so is read-only; no
 * proprietary bytes are written into this repository.
 */
public class PsyChainProbe extends AbstractJni {
    private final AndroidEmulator emulator;
    private final Module module;
    private final UnidbgPointer buf, inPcm, outPcm;
    private int frame = 0, psyN = 0, cqN = 0, upN = 0;
    private static int PB_MIN = 1580, PB_MAX = 100000;

    public PsyChainProbe(String so) {
        emulator = AndroidEmulatorBuilder.for64Bit().setProcessName("com.h.psychain")
                .addBackendFactory(new com.github.unidbg.arm.backend.Unicorn2Factory(true)).build();
        Memory m = emulator.getMemory();
        m.setLibraryResolver(new AndroidResolver(23));
        module = emulator.loadLibrary(new File(so), true);
        buf = m.malloc(0x20000, true).getPointer();
        inPcm = m.malloc(0x20000, true).getPointer();
        outPcm = m.malloc(0x20000, true).getPointer();
    }

    private static String arr16(Emulator<?> e, long p, int n) {
        UnidbgPointer q = UnidbgPointer.pointer(e, p);
        if (q == null) return "NULL";
        StringBuilder sb = new StringBuilder();
        try {
            for (int i = 0; i < n; i++) sb.append(q.getShort(i * 2)).append(',');
        } catch (Throwable t) { sb.append("ERR"); }
        return sb.toString();
    }

    private static String ctrl(Emulator<?> e, long p) {
        UnidbgPointer q = UnidbgPointer.pointer(e, p);
        if (q == null) return "NULL";
        StringBuilder sb = new StringBuilder();
        try {
            for (int i = 0; i < 16; i++) sb.append(String.format("%04x,", q.getShort(i * 2) & 0xffff));
        } catch (Throwable t) { sb.append("ERR"); }
        return sb.toString();
    }

    public void installHooks(boolean extra) {
        IHookZz hz = HookZz.getInstance(emulator);

        if (extra) {
            hz.wrap(module.findSymbolByName("ObjSignalJudge", false), new WrapCallback<HookZzArm64RegisterContext>() {
                @Override public void preCall(Emulator<?> e, HookZzArm64RegisterContext c, HookEntryInfo i) {}
                @Override public void postCall(Emulator<?> e, HookZzArm64RegisterContext c, HookEntryInfo i) {}
            });
            hz.wrap(module.findSymbolByName("CheckMS", false), new WrapCallback<HookZzArm64RegisterContext>() {
                @Override public void preCall(Emulator<?> e, HookZzArm64RegisterContext c, HookEntryInfo i) {}
                @Override public void postCall(Emulator<?> e, HookZzArm64RegisterContext c, HookEntryInfo i) {}
            });
            hz.wrap(module.findSymbolByName("BandwidthDetection", false), new WrapCallback<HookZzArm64RegisterContext>() {
                @Override public void preCall(Emulator<?> e, HookZzArm64RegisterContext c, HookEntryInfo i) {}
                @Override public void postCall(Emulator<?> e, HookZzArm64RegisterContext c, HookEntryInfo i) {}
            });
            hz.wrap(module.findSymbolByName("BandwidthLimit", false), new WrapCallback<HookZzArm64RegisterContext>() {
                @Override public void preCall(Emulator<?> e, HookZzArm64RegisterContext c, HookEntryInfo i) {}
                @Override public void postCall(Emulator<?> e, HookZzArm64RegisterContext c, HookEntryInfo i) {}
            });
        }

        hz.wrap(module.findSymbolByName("CalcPsyScale", false), new WrapCallback<HookZzArm64RegisterContext>() {
            private long sf = 0, psyIn = 0, out = 0;
            private int add = 0, nb = 0;
            @Override public void preCall(Emulator<?> e, HookZzArm64RegisterContext c, HookEntryInfo i) {
                psyN++;
                sf = c.getLongArg(0); add = (short) c.getLongArg(1); psyIn = c.getLongArg(2);
                nb = (short) c.getLongArg(3); out = c.getLongArg(4);
            }
            @Override public void postCall(Emulator<?> e, HookZzArm64RegisterContext c, HookEntryInfo i) {
                System.out.println("PSY#" + psyN + " add=" + add + " nb=" + nb
                        + " IN=" + arr16(e, psyIn, 32) + " SF=" + arr16(e, sf, 32)
                        + " OUT=" + arr16(e, out, 32));
            }
        });

        hz.wrap(module.findSymbolByName("CalcQuantScale", false), new WrapCallback<HookZzArm64RegisterContext>() {
            private long a = 0, b = 0, out = 0;
            private int nb = 0;
            @Override public void preCall(Emulator<?> e, HookZzArm64RegisterContext c, HookEntryInfo i) {
                cqN++; a = c.getLongArg(0); b = c.getLongArg(1); nb = (short) c.getLongArg(2); out = c.getLongArg(3);
            }
            @Override public void postCall(Emulator<?> e, HookZzArm64RegisterContext c, HookEntryInfo i) {
                System.out.println("CQ#" + cqN + " A=" + arr16(e, a, 32) + " B=" + arr16(e, b, 32)
                        + " OUT=" + arr16(e, out, 32));
            }
        });

        final int[] packPos = {0};
        hz.wrap(module.findSymbolByName("PackBits64", false), new WrapCallback<HookZzArm64RegisterContext>() {
            @Override public void preCall(Emulator<?> e, HookZzArm64RegisterContext c, HookEntryInfo i) {
                int len = c.getIntArg(2);
                long val = c.getLongArg(0) & ((len == 64) ? -1L : ((1L << len) - 1L));
                if (packPos[0] >= PB_MIN && packPos[0] < PB_MAX)
                    System.out.println("PB @" + packPos[0] + " n=" + len + " v=" + Long.toHexString(val));
                packPos[0] += len;
            }
            @Override public void postCall(Emulator<?> e, HookZzArm64RegisterContext c, HookEntryInfo i) {}
        });

        hz.wrap(module.findSymbolByName("PackMDCTRes", false), new WrapCallback<HookZzArm64RegisterContext>() {
            private int n = 0;
            @Override public void preCall(Emulator<?> e, HookZzArm64RegisterContext c, HookEntryInfo i) {
                n++;
                System.out.println("RES#" + n + " x0=" + c.getLongArg(0) + " x1=" + c.getLongArg(1)
                        + " x2=" + c.getLongArg(2) + " x3=" + c.getLongArg(3) + " w4=" + c.getIntArg(4));
            }
            @Override public void postCall(Emulator<?> e, HookZzArm64RegisterContext c, HookEntryInfo i) {}
        });

        hz.wrap(module.findSymbolByName("CountBitsRough", false), new WrapCallback<HookZzArm64RegisterContext>() {
            private int n = 0;
            @Override public void preCall(Emulator<?> e, HookZzArm64RegisterContext c, HookEntryInfo i) { n++; }
            @Override public void postCall(Emulator<?> e, HookZzArm64RegisterContext c, HookEntryInfo i) {
                System.out.println("CBR#" + n + "=" + c.getLongArg(0));
            }
        });

        hz.wrap(module.findSymbolByName("UpdatePsyQuantScaleQuater", false), new WrapCallback<HookZzArm64RegisterContext>() {
            private long qs = 0, psy = 0, cp = 0, bd = 0, wid = 0;
            private String psyS, wS, bdInS, qInS, ctrlInS;
            @Override public void preCall(Emulator<?> e, HookZzArm64RegisterContext c, HookEntryInfo i) {
                upN++;
                qs = c.getLongArg(0); psy = c.getLongArg(1); cp = c.getLongArg(2);
                ctrlInS = ctrl(e, cp);
                UnidbgPointer ctl = UnidbgPointer.pointer(e, cp);
                if (ctl != null) {
                    try { bd = ctl.getLong(8); wid = ctl.getLong(0x10); } catch (Throwable t) {}
                }
                psyS = arr16(e, psy, 32);
                wS = arr16(e, wid, 32);
                bdInS = arr16(e, bd, 32);
                qInS = arr16(e, qs, 32);
            }
            @Override public void postCall(Emulator<?> e, HookZzArm64RegisterContext c, HookEntryInfo i) {
                System.out.println("UP#" + upN + " CTRL_IN=" + ctrlInS + " CTRL_OUT=" + ctrl(e, cp)
                        + " PSY=" + psyS + " W=" + wS
                        + " BDIN=" + bdInS + " QIN=" + qInS
                        + " BDOUT=" + arr16(e, bd, 32)
                        + " QOUT=" + arr16(e, qs, 32));
            }
        });

        hz.wrap(module.findSymbolByName("AudioL2hcEncApply", false), new WrapCallback<HookZzArm64RegisterContext>() {
            @Override public void preCall(Emulator<?> e, HookZzArm64RegisterContext c, HookEntryInfo i) {
                System.out.println("APPLY#" + frame);
            }
            @Override public void postCall(Emulator<?> e, HookZzArm64RegisterContext c, HookEntryInfo i) {}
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
            fill(mode, rate, N, frame, pcm);
            inPcm.write(0, pcm, 0, pcm.length);
            io.setLong(0, inPcm.peer); io.setInt(8, pcm.length);
            io.setLong(0x10, outPcm.peer); io.setInt(0x18, 0x10000);
            int rc = ap.call(emulator, state, io).intValue();
            int nb = io.getInt(0x18);
            byte[] out = new byte[nb]; outPcm.read(0, out, 0, nb); all.write(out);
            System.out.println("FRAMEBYTES#" + frame + " rc=" + rc + " bytes=" + nb);
        }
        java.io.FileOutputStream fos = new java.io.FileOutputStream(outPath); fos.write(all.toByteArray()); fos.close();
    }

    public static void main(String[] a) throws Exception {
        if (a.length > 8) { PB_MIN = Integer.parseInt(a[7]); PB_MAX = Integer.parseInt(a[8]); }
        PsyChainProbe h = new PsyChainProbe(a[0]);
        h.installHooks(a.length > 6 && "extra".equals(a[6]));
        String mode = a.length > 5 ? a[5] : "sig1";
        h.run(Integer.parseInt(a[2]), Integer.parseInt(a[3]), 320, Integer.parseInt(a[4]), a[1], mode);
        h.emulator.close();
    }
}
