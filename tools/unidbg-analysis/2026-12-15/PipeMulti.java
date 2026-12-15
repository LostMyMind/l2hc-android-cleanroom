package com.github.unidbg.l2hc;
import com.github.unidbg.*;
import com.github.unidbg.Emulator;
import com.github.unidbg.Module;
import com.github.unidbg.Symbol;
import com.github.unidbg.hook.hookzz.*;
import com.github.unidbg.linux.android.AndroidEmulatorBuilder;
import com.github.unidbg.linux.android.AndroidResolver;
import com.github.unidbg.linux.android.dvm.AbstractJni;
import com.github.unidbg.memory.Memory;
import com.github.unidbg.pointer.UnidbgPointer;
import java.io.File;

/** Dump Huawei Mdct preCall win_in for several consecutive frames. */
public class PipeMulti extends AbstractJni {
    private final AndroidEmulator emulator;
    private final Module module;
    private final UnidbgPointer buf, inPcm, outPcm;
    private final int[] dumpLen = {0};
    private int mdctN = 0;

    public PipeMulti(String so) {
        emulator = AndroidEmulatorBuilder.for64Bit().setProcessName("com.h.pipemulti")
                .addBackendFactory(new com.github.unidbg.arm.backend.Unicorn2Factory(true)).build();
        Memory m = emulator.getMemory();
        m.setLibraryResolver(new AndroidResolver(23));
        module = emulator.loadLibrary(new File(so), true);
        buf = m.malloc(0x20000, true).getPointer();
        inPcm = m.malloc(0x20000, true).getPointer();
        outPcm = m.malloc(0x20000, true).getPointer();
    }

    public void install() {
        IHookZz hz = HookZz.getInstance(emulator);
        hz.wrap(module.findSymbolByName("Mdct", false), new WrapCallback<HookZzArm64RegisterContext>() {
            @Override public void preCall(Emulator<?> e, HookZzArm64RegisterContext ctx, HookEntryInfo info) {
                mdctN++;
                if (mdctN > 8) return;
                UnidbgPointer p = UnidbgPointer.pointer(e, ctx.getLongArg(1));
                if (p == null) { System.out.println("PREWIN#" + mdctN + ":NULL"); return; }
                StringBuilder sb = new StringBuilder("PREWIN#" + mdctN + ":");
                for (int k = 0; k < dumpLen[0]; k++) sb.append(String.format("%.1f,", p.getFloat(k * 4)));
                System.out.println(sb);
            }
            @Override public void postCall(Emulator<?> e, HookZzArm64RegisterContext ctx, HookEntryInfo info) {}
        });
    }

    static int sample(int frame, int ch, int i) {
        int base = (frame + 1) * 10000 + ch * 300000;
        int v = base + i * 13;
        if (v > 7000000) v = 7000000;
        return v;
    }

    static void put24(byte[] pcm, int i, int ch, int v) {
        int o = i * 6 + ch * 3;
        pcm[o] = (byte) v;
        pcm[o + 1] = (byte) (v >> 8);
        pcm[o + 2] = (byte) (v >> 16);
    }

    public void run(int rate, int N, int br, int frames) {
        dumpLen[0] = 2 * N;
        UnidbgPointer params = (UnidbgPointer) buf.share(0);
        params.setInt(0, rate);
        params.setShort(4, (short) 24);
        params.setShort(6, (short) 2);
        params.setShort(8, (short) N);
        params.setShort(10, (short) br);
        Symbol gs = module.findSymbolByName("AudioL2hcEncGetSize", false);
        Symbol ini = module.findSymbolByName("AudioL2hcEncInit", false);
        Symbol sp = module.findSymbolByName("AudioL2hcEncSetParam", false);
        Symbol ap = module.findSymbolByName("AudioL2hcEncApply", false);
        UnidbgPointer zp = (UnidbgPointer) buf.share(0x100);
        gs.call(emulator, zp);
        int sz = zp.getInt(0);
        UnidbgPointer blk = emulator.getMemory().malloc((sz + 63) & ~63, true).getPointer();
        UnidbgPointer st = (UnidbgPointer) buf.share(0x200);
        ini.call(emulator, st, blk, sz);
        sp.call(emulator, st.getLong(0), params);
        long state = st.getLong(0);

        byte[] pcm = new byte[N * 2 * 3];
        UnidbgPointer io = (UnidbgPointer) buf.share(0x300);
        for (int f = 0; f < frames; f++) {
            for (int i = 0; i < N; i++) {
                put24(pcm, i, 0, sample(f, 0, i));
                put24(pcm, i, 1, sample(f, 1, i));
            }
            System.out.printf("FRAME#%d L0=%d L%d=%d R0=%d R%d=%d%n",
                    f, sample(f, 0, 0), N - 1, sample(f, 0, N - 1),
                    sample(f, 1, 0), N - 1, sample(f, 1, N - 1));
            inPcm.write(0, pcm, 0, pcm.length);
            io.setLong(0, inPcm.peer);
            io.setInt(8, pcm.length);
            io.setLong(0x10, outPcm.peer);
            io.setInt(0x18, 0x10000);
            int rc = ap.call(emulator, state, io).intValue();
            System.out.println("APPLY#" + f + " rc=" + rc + " mdctN=" + mdctN);
        }
    }

    public static void main(String[] a) throws Exception {
        PipeMulti h = new PipeMulti(a[0]);
        h.install();
        int rate = a.length > 1 ? Integer.parseInt(a[1]) : 48000;
        int N = a.length > 2 ? Integer.parseInt(a[2]) : 480;
        int frames = a.length > 3 ? Integer.parseInt(a[3]) : 4;
        h.run(rate, N, 320, frames);
        h.emulator.close();
    }
}
