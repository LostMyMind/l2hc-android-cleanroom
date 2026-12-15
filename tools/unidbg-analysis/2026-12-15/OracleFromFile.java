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

import java.io.File;
import java.nio.file.Files;
import java.nio.file.Paths;

/**
 * Unified-input Huawei oracle: read PCM from a file (byte-identical to what the
 * clean host driver consumes), encode with the real libl2hcV2.so, write bitstream.
 * Also generates the PCM file from `mode` using the SAME fill() as
 * GfDecisionProbe/PsyChainProbe (java.util.Random for noise) when -gen is given,
 * so there is a single source of truth for the input.
 *
 * Usage:
 *   gen:  OracleFromFile <so> <pcmOut> <mode> gen [frames]
 *   enc:  OracleFromFile <so> <pcmIn> <mode> enc <pcmFile> <bitstreamOut> [frames]
 */
public class OracleFromFile extends AbstractJni {
    private final AndroidEmulator emulator;
    private final Module module;
    private final UnidbgPointer buf, inPcm, outPcm;

    public OracleFromFile(String so) {
        emulator = AndroidEmulatorBuilder.for64Bit().setProcessName("com.h.oracle")
                .addBackendFactory(new Unicorn2Factory(true)).build();
        Memory m = emulator.getMemory();
        m.setLibraryResolver(new AndroidResolver(23));
        module = emulator.loadLibrary(new File(so), true);
        buf = m.malloc(0x20000, true).getPointer();
        inPcm = m.malloc(0x20000, true).getPointer();
        outPcm = m.malloc(0x20000, true).getPointer();
    }

    static void put24(byte[] pcm, int i, int ch, int v) {
        int o = i * 6 + ch * 3;
        pcm[o] = (byte) v; pcm[o + 1] = (byte) (v >> 8); pcm[o + 2] = (byte) (v >> 16);
    }

    /** Exactly mirrors GfDecisionProbe.fill / PsyChainProbe.fill. */
    static byte[] fill(String mode, int rate, int N, int f) {
        java.util.Random rnd = new java.util.Random(1 + f);
        double f1 = 440, f2 = 1200, a1 = 0.5, a2 = 0.3, r1 = 440, r2 = 1200, b1 = 0.5, b2 = 0.3;
        if ("sig2".equals(mode)) { f1 = 330; f2 = 2500; a1 = 0.4; a2 = 0.25; r1 = 660; r2 = 1800; b1 = 0.35; b2 = 0.2; }
        byte[] pcm = new byte[N * 2 * 3];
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
        return pcm;
    }

    public void encode(int rate, int N, int br, byte[] pcm, String out) {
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
        UnidbgPointer io = (UnidbgPointer) buf.share(0x300);
        inPcm.write(0, pcm, 0, pcm.length);
        io.setLong(0, inPcm.peer); io.setInt(8, pcm.length);
        io.setLong(0x10, outPcm.peer); io.setInt(0x18, 0x10000);
        int rc = ap.call(emulator, state, io).intValue();
        int nb = io.getInt(0x18);
        byte[] frame = new byte[nb]; outPcm.read(0, frame, 0, nb);
        try {
            java.io.FileOutputStream fos = new java.io.FileOutputStream(out);
            fos.write(frame); fos.close();
        } catch (Exception e) { e.printStackTrace(); }
        System.out.println("ORACLE rc=" + rc + " bytes=" + nb + " out=" + out);
    }

    public static void main(String[] a) throws Exception {
        String so = a[0], mode = a[2], cmd = a[3];
        int rate = 96000, N = 960, br = 320;
        if ("gen".equals(cmd)) {
            // a[1] = pcm output path, a[4] optional frames
            int frames = a.length > 4 ? Integer.parseInt(a[4]) : 1;
            java.io.ByteArrayOutputStream bos = new java.io.ByteArrayOutputStream();
            for (int f = 0; f < frames; f++) bos.write(fill(mode, rate, N, f));
            Files.write(Paths.get(a[1]), bos.toByteArray());
            System.out.println("GEN pcm=" + a[1] + " bytes=" + bos.size());
        } else {
            // a[1] unused; a[4]=pcmFile a[5]=bitstreamOut a[6] optional frames
            int frames = a.length > 6 ? Integer.parseInt(a[6]) : 1;
            byte[] all = Files.readAllBytes(Paths.get(a[4]));
            int per = N * 2 * 3;
            OracleFromFile h = new OracleFromFile(so);
            java.io.ByteArrayOutputStream bos = new java.io.ByteArrayOutputStream();
            java.io.File tmp = java.io.File.createTempFile("oracle", ".bin");
            for (int f = 0; f < frames; f++) {
                byte[] pcm = new byte[per];
                System.arraycopy(all, f * per, pcm, 0, per);
                h.encode(rate, N, br, pcm, tmp.getAbsolutePath());
                bos.write(Files.readAllBytes(tmp.toPath()));
            }
            Files.write(Paths.get(a[5]), bos.toByteArray());
            tmp.delete();
            h.emulator.close();
        }
    }
}
