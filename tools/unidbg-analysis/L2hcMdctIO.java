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

import java.io.File;

public class L2hcMdctIO extends AbstractJni {
    private final AndroidEmulator emulator;
    private final Module module;
    private final UnidbgPointer buf, inPcm, outPcm;
    private int n = 0;

    public L2hcMdctIO(String soPath) {
        emulator = AndroidEmulatorBuilder.for64Bit()
                .setProcessName("com.huawei.l2hc.mdctio")
                .addBackendFactory(new com.github.unidbg.arm.backend.Unicorn2Factory(true))
                .build();
        Memory memory = emulator.getMemory();
        memory.setLibraryResolver(new AndroidResolver(23));
        module = emulator.loadLibrary(new File(soPath), true);
        buf = memory.malloc(0x20000, true).getPointer();
        inPcm = memory.malloc(0x20000, true).getPointer();
        outPcm = memory.malloc(0x20000, true).getPointer();
    }

    public void installHooks() {
        IHookZz hz = HookZz.getInstance(emulator);
        final int[] fftN = {0};
        hz.wrap(module.findSymbolByName("FFT", false),
            new WrapCallback<HookZzArm64RegisterContext>() {
                @Override public void preCall(Emulator<?> e, HookZzArm64RegisterContext ctx, HookEntryInfo info) {
                    fftN[0]++;
                    if (fftN[0] > 1) return;
                    long in = ctx.getLongArg(0);
                    int len = ctx.getIntArg(1);
                    UnidbgPointer p = UnidbgPointer.pointer(e, in);
                    System.out.printf("FFT_IN len=%d ptr=%#x%n", len, in);
                    if (p != null) {
                        StringBuilder sb = new StringBuilder("FFTIN:");
                        for (int k = 0; k < 8; k++) sb.append(String.format("(%.0f,%.0f)", p.getFloat(k*8), p.getFloat(k*8+4)));
                        System.out.println(sb);
                    }
                }
                @Override public void postCall(Emulator<?> e, HookZzArm64RegisterContext ctx, HookEntryInfo info) {
                    if (fftN[0] != 1) return;
                    long in = ctx.getLongArg(0);
                    UnidbgPointer p = UnidbgPointer.pointer(e, in);
                    if (p != null) {
                        StringBuilder sb = new StringBuilder("FFTOUT:");
                        for (int k = 0; k < 8; k++) sb.append(String.format("(%.0f,%.0f)", p.getFloat(k*8), p.getFloat(k*8+4)));
                        System.out.println(sb);
                    }
                }
            });
        final int[] twN = {0};
        hz.wrap(module.findSymbolByName("MdctNeonPreTwiddle", false),
            new WrapCallback<HookZzArm64RegisterContext>() {
                @Override public void preCall(Emulator<?> e, HookZzArm64RegisterContext ctx, HookEntryInfo info) {
                    twN[0]++;
                    if (twN[0] > 2) return;
                    long inp = ctx.getLongArg(0);
                    UnidbgPointer p = UnidbgPointer.pointer(e, inp);
                    if (p != null) {
                        StringBuilder sb = new StringBuilder("PRETW#"+twN[0]+":");
                        for (int k = 0; k < 16; k++) sb.append(String.format("%.0f,", p.getFloat(k*4)));
                        System.out.println(sb);
                        if (twN[0]==1) {
                            StringBuilder full = new StringBuilder("PRETW_FULL:");
                            for (int k = 0; k < 1920; k++) full.append(String.format("%.0f,", p.getFloat(k*4)));
                            System.out.println(full);
                        }
                    }
                }
                @Override public void postCall(Emulator<?> e, HookZzArm64RegisterContext ctx, HookEntryInfo info) { }
            });
        final long[] x0 = {0}, x1 = {0};
        hz.wrap(module.findSymbolByName("Mdct", false),
            new WrapCallback<HookZzArm64RegisterContext>() {
                @Override public void preCall(Emulator<?> e, HookZzArm64RegisterContext ctx, HookEntryInfo info) {
                    x0[0] = ctx.getLongArg(0);
                    x1[0] = ctx.getLongArg(1);
                    if (n == 0) {
                        UnidbgPointer pin = UnidbgPointer.pointer(e, x1[0]);
                        if (pin != null) {
                            StringBuilder sb = new StringBuilder("MDCT_INPUT:");
                            for (int k = 0; k < 16; k++) sb.append(String.format("%.0f,", pin.getFloat(k*4)));
                            System.out.println(sb);
                        }
                    }
                }
                @Override public void postCall(Emulator<?> e, HookZzArm64RegisterContext ctx, HookEntryInfo info) {
                    n++;
                    if (n > 2) return;
                    System.out.printf("MDCT#%d x0(out)=%#x x1(fft)=%#x%n", n, x0[0], x1[0]);
                    UnidbgPointer po = UnidbgPointer.pointer(e, x0[0]);
                    UnidbgPointer pf = UnidbgPointer.pointer(e, x1[0]);
                    if (po != null) {
                        StringBuilder sb = new StringBuilder("MDCT_X0:");
                        for (int k = 0; k < 16; k++) sb.append(String.format("%.0f,", po.getFloat(k*4)));
                        System.out.println(sb);
                        if (n == 1) {
                            StringBuilder full = new StringBuilder("X0_FULL:");
                            for (int k = 0; k < 960; k++) full.append(String.format("%.2f,", po.getFloat(k*4)));
                            System.out.println(full);
                        }
                    }
                    if (pf != null) {
                        StringBuilder sb = new StringBuilder("MDCT_X1:");
                        for (int k = 0; k < 16; k++) sb.append(String.format("%.0f,", pf.getFloat(k*4)));
                        System.out.println(sb);
                    }
                }
            });
        // GetScaleFactor input = the actual spectrum used for SF
        final long[] gsSpec = {0};
        final int[] gsn = {0};
        hz.wrap(module.findSymbolByName("GetScaleFactor", false),
            new WrapCallback<HookZzArm64RegisterContext>() {
                @Override public void preCall(Emulator<?> e, HookZzArm64RegisterContext ctx, HookEntryInfo info) {
                    gsn[0]++;
                    if (gsn[0] == 1) gsSpec[0] = ctx.getLongArg(0);
                }
                @Override public void postCall(Emulator<?> e, HookZzArm64RegisterContext ctx, HookEntryInfo info) { }
            });
    }

    public void runEncode(int rate, int N, int br, byte[] pcm) {
        UnidbgPointer params = (UnidbgPointer) buf.share(0x0000);
        params.setInt(0, rate); params.setShort(4,(short)24); params.setShort(6,(short)2);
        params.setShort(8,(short)N); params.setShort(10,(short)br);
        Symbol gs=module.findSymbolByName("AudioL2hcEncGetSize",false);
        Symbol ini=module.findSymbolByName("AudioL2hcEncInit",false);
        Symbol sp=module.findSymbolByName("AudioL2hcEncSetParam",false);
        Symbol ap=module.findSymbolByName("AudioL2hcEncApply",false);
        UnidbgPointer sizePtr=(UnidbgPointer)buf.share(0x100); gs.call(emulator,sizePtr);
        int sz=sizePtr.getInt(0);
        UnidbgPointer stateBlock=emulator.getMemory().malloc((sz+63)&~63,true).getPointer();
        UnidbgPointer stateOut=(UnidbgPointer)buf.share(0x200);
        ini.call(emulator,stateOut,stateBlock,sz);
        sp.call(emulator,stateOut.getLong(0),params);
        UnidbgPointer io=(UnidbgPointer)buf.share(0x300);
        inPcm.write(0,pcm,0,pcm.length);
        io.setLong(0,inPcm.peer); io.setInt(8,pcm.length);
        io.setLong(0x10,outPcm.peer); io.setInt(0x18,0x10000);
        int rc=ap.call(emulator,stateOut.getLong(0),io).intValue();
        System.out.printf("Apply rc=%d%n", rc);
    }

    public static void main(String[] args) throws Exception {
        L2hcMdctIO h = new L2hcMdctIO(args[0]);
        h.installHooks();
        int rate=args.length>1?Integer.parseInt(args[1]):96000;
        int N=args.length>2?Integer.parseInt(args[2]):960;
        byte[] pcm=new byte[N*2*3];
        for(int i=0;i<N;i++){
            double t=(double)i/rate;
            double sl=Math.sin(2*Math.PI*440*t)*0.5+Math.sin(2*Math.PI*1200*t)*0.3;
            double sr=Math.cos(2*Math.PI*440*t)*0.5+Math.cos(2*Math.PI*800*t)*0.3;
            int vl=(int)(sl*8388600.0),vr=(int)(sr*8388600.0);
            pcm[i*6]=(byte)vl;pcm[i*6+1]=(byte)(vl>>8);pcm[i*6+2]=(byte)(vl>>16);
            pcm[i*6+3]=(byte)vr;pcm[i*6+4]=(byte)(vr>>8);pcm[i*6+5]=(byte)(vr>>16);
        }
        h.runEncode(rate,N,320,pcm);
        h.emulator.close();
    }
}
