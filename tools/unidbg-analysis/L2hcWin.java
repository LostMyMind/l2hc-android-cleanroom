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
import com.sun.jna.Pointer;

import java.io.File;

// Dump the windowed time buffer that Huawei passes into Mdct.
// Mdct(x0=out, x1=?, x2=config); MdctNeonPreTwiddle(x0=Mdct.x1, ...) is the windowed input.
public class L2hcWin extends AbstractJni {
    private final AndroidEmulator emulator;
    private final Module module;
    private final UnidbgPointer buf, inPcm, outPcm;
    private int n = 0;

    public L2hcWin(String soPath) {
        emulator = AndroidEmulatorBuilder.for64Bit()
                .setProcessName("com.huawei.l2hc.win")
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
        // MdctNeonPreTwiddle: x0 is the windowed 2N float buffer (from T2F sp+0x50)
        Symbol s = module.findSymbolByName("MdctNeonPreTwiddle", false);
        if (s == null) { System.out.println("NO_PRE_TW"); return; }
        hz.wrap(s, new WrapCallback<HookZzArm64RegisterContext>() {
            @Override public void preCall(Emulator<?> e, HookZzArm64RegisterContext ctx, HookEntryInfo info) {
                n++;
                if (n != 1) return;
                // try both getPointerArg and emulator context
                long addr = e.getContext().getLongArg(0);
                if (addr == 0) {
                    Pointer p0 = ctx.getPointerArg(0);
                    addr = com.sun.jna.Pointer.nativeValue(p0);
                }
                System.out.printf("PRETW x0ptr=%#x%n", addr);
                UnidbgPointer up = UnidbgPointer.pointer(e, addr);
                if (up != null) {
                    StringBuilder sb = new StringBuilder("WIN48:");
                    for (int k = 0; k < 48; k++) sb.append(String.format("%.0f,", up.getFloat(k*4)));
                    System.out.println(sb);
                    StringBuilder full = new StringBuilder("WIN_FULL:");
                    for (int k = 0; k < 1920; k++) full.append(String.format("%.0f,", up.getFloat(k*4)));
                    System.out.println(full);
                }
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
        System.out.printf("Apply rc=%d pretcalls=%d%n", rc, n);
    }

    public static void main(String[] args) throws Exception {
        L2hcWin h = new L2hcWin(args[0]);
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
