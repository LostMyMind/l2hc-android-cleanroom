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

public class L2hcQuant extends AbstractJni {
    private final AndroidEmulator emulator;
    private final Module module;
    private final UnidbgPointer buf, inPcm, outPcm;
    private int n = 0;
    private long savedQ=0;
    private long savedSpec=0;

    public L2hcQuant(String soPath) {
        emulator = AndroidEmulatorBuilder.for64Bit()
                .setProcessName("com.huawei.l2hc.quant")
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
        hz.wrap(module.findSymbolByName("QuantMDCT", false),
            new WrapCallback<HookZzArm64RegisterContext>() {
                @Override public void preCall(Emulator<?> e, HookZzArm64RegisterContext ctx, HookEntryInfo info) {
                    n++;
                    if (n > 8) return;
                    long spec = ctx.getLongArg(0);   // x0 = spectrum
                    savedSpec = spec;
                    if (n == 6) {
                        UnidbgPointer ps0 = UnidbgPointer.pointer(e, spec);
                        if (ps0 != null) {
                            StringBuilder fs = new StringBuilder("SPECPRE:");
                            for (int k = 0; k < 960; k++) fs.append(String.format("%.1f,", ps0.getFloat(k*4)));
                            System.out.println(fs);
                        }
                    }
                    long bd   = ctx.getLongArg(1);   // x1 = bitdepth array
                    long scale= ctx.getLongArg(2);   // x2 = scale array
                    long bnds = ctx.getLongArg(3);   // x3 = [q, sign, band_start, band_end]
                    UnidbgPointer pbd = UnidbgPointer.pointer(e, bd);
                    UnidbgPointer psc = UnidbgPointer.pointer(e, scale);
                    UnidbgPointer pbn = UnidbgPointer.pointer(e, bnds);
                    System.out.printf("QUANT#%d spec=%#x bd=%#x scale=%#x bnds=%#x%n", n, spec, bd, scale, bnds);
                    if (pbd != null && psc != null) {
                        StringBuilder s1 = new StringBuilder("BITDEPTH:");
                        StringBuilder s2 = new StringBuilder("SCALE:");
                        for (int b = 0; b < 32; b++) {
                            s1.append(pbd.getShort(b*2)).append(",");
                            s2.append(psc.getShort(b*2)).append(",");
                        }
                        System.out.println("BD#"+n+":"+s1);
                        System.out.println("SC#"+n+":"+s2);
                    }
                    if (pbn != null) {
                        savedQ = pbn.getLong(0);
                        System.out.printf("  q=%#x sign=%#x%n", pbn.getLong(0), pbn.getLong(8));
                    }
                }
                @Override public void postCall(Emulator<?> e, HookZzArm64RegisterContext ctx, HookEntryInfo info) {
                    if (n > 6 || savedQ == 0) return;
                    UnidbgPointer q = UnidbgPointer.pointer(e, savedQ);
                    if (q == null) return;
                    int nonzero=0, sum=0, maxq=0;
                    StringBuilder sb = new StringBuilder("QVALS:");
                    for (int k = 0; k < 40; k++) {
                        int v = q.getInt(k*4);
                        sb.append(v).append(",");
                    }
                    for (int k = 0; k < 960; k++) {
                        int v = q.getInt(k*4);
                        if (v != 0) nonzero++;
                        sum += v;
                        if (v > maxq) maxq = v;
                    }
                    System.out.println(sb);
                    System.out.printf("QSTAT nonzero=%d/960 sum=%d max=%d%n", nonzero, sum, maxq);
                    if (n == 6 && savedSpec != 0) {
                        UnidbgPointer ps = UnidbgPointer.pointer(e, savedSpec);
                        if (ps != null) {
                            StringBuilder fs = new StringBuilder("SPECFULL:");
                            for (int k = 0; k < 960; k++) fs.append(String.format("%.1f,", ps.getFloat(k*4)));
                            System.out.println(fs);
                        }
                    }
                    if (n == 5 || n == 6) {
                        StringBuilder fq = new StringBuilder("QFULL"+n+":");
                        for (int k = 0; k < 960; k++) fq.append(q.getInt(k*4)).append(",");
                        System.out.println(fq);
                    }
                }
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
        System.out.printf("Apply rc=%d quant_calls=%d%n", rc, n);
    }

    public static void main(String[] args) throws Exception {
        L2hcQuant h = new L2hcQuant(args[0]);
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
