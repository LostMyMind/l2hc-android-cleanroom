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
import java.util.*;

public class L2hcCallsLowRate extends AbstractJni {
    private final AndroidEmulator emulator;
    private final Module module;
    private final UnidbgPointer buf, inPcm, outPcm;
    private final Map<String, int[]> counts = new LinkedHashMap<String, int[]>();

    public L2hcCallsLowRate(String soPath) {
        emulator = AndroidEmulatorBuilder.for64Bit()
                .setProcessName("com.huawei.l2hc.calls")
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
        String[] syms = {
            "EncodeMDCT", "QuantMDCT", "PackMDCT", "CountBitsExact", "Mdct",
            "L2hcQmfAnalysis", "L2hcPreemphasizeFilter", "L2hcDcFilter",
            "L2hcEncLLB", "L2hcEncLHB", "L2hcEncHLB", "L2hcEncHHB",
            "L2hcEncQuantLLB", "L2hcEncQuantLHB", "L2hcEncQuantHLB", "L2hcEncQuantHHB",
            "L2hcQuantInit", "L2hcQuantUpdate", "L2hcPitchSearch", "L2hcFastLTP",
            "L2hcLpcAnalys", "L2hcFastPitchSearch", "L2hcFinePitchSearch",
            "EncoderForCommon", "EncoderForHighCost", "L2hcOnlyEncoder"
        };
        for (final String sn : syms) {
            Symbol sym = module.findSymbolByName(sn, false);
            if (sym == null) { System.out.println("NO_SYM " + sn); continue; }
            final int[] c = {0};
            counts.put(sn, c);
            hz.wrap(sym, new WrapCallback<HookZzArm64RegisterContext>() {
                @Override public void preCall(Emulator<?> e, HookZzArm64RegisterContext ctx, HookEntryInfo info) {
                    c[0]++;
                }
            });
        }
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
        System.out.printf("Apply rc=%d out_bytes=%d rate=%d N=%d br=%d%n", rc, io.getInt(0x18), rate, N, br);
        for (Map.Entry<String,int[]> e : counts.entrySet())
            System.out.printf("  %-26s %d%n", e.getKey(), e.getValue()[0]);
    }

    public static void main(String[] args) throws Exception {
        L2hcCallsLowRate h = new L2hcCallsLowRate(args[0]);
        h.installHooks();
        int rate=args.length>1?Integer.parseInt(args[1]):96000;
        int N=args.length>2?Integer.parseInt(args[2]):960;
        int br=args.length>3?Integer.parseInt(args[3]):320;
        byte[] pcm=new byte[N*2*3];
        for(int i=0;i<N;i++){
            double t=(double)i/rate;
            double sl=Math.sin(2*Math.PI*440*t)*0.5+Math.sin(2*Math.PI*1200*t)*0.3;
            double sr=Math.cos(2*Math.PI*440*t)*0.5+Math.cos(2*Math.PI*800*t)*0.3;
            int vl=(int)(sl*8388600.0),vr=(int)(sr*8388600.0);
            pcm[i*6]=(byte)vl;pcm[i*6+1]=(byte)(vl>>8);pcm[i*6+2]=(byte)(vl>>16);
            pcm[i*6+3]=(byte)vr;pcm[i*6+4]=(byte)(vr>>8);pcm[i*6+5]=(byte)(vr>>16);
        }
        h.runEncode(rate,N,br,pcm);
        h.emulator.close();
    }
}
