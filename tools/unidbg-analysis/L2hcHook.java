package com.github.unidbg.l2hc;

import com.github.unidbg.AndroidEmulator;
import com.github.unidbg.Emulator;
import com.github.unidbg.Module;
import com.github.unidbg.Symbol;
import com.github.unidbg.hook.hookzz.HookZz;
import com.github.unidbg.hook.hookzz.IHookZz;
import com.github.unidbg.hook.hookzz.WrapCallback;
import com.github.unidbg.hook.hookzz.HookEntryInfo;
import com.github.unidbg.hook.hookzz.HookZzArm64RegisterContext;
import com.github.unidbg.linux.android.AndroidEmulatorBuilder;
import com.github.unidbg.linux.android.AndroidResolver;
import com.github.unidbg.linux.android.dvm.AbstractJni;
import com.github.unidbg.memory.Memory;
import com.github.unidbg.pointer.UnidbgPointer;
import com.sun.jna.Pointer;

import java.io.File;

public class L2hcHook extends AbstractJni {
    private final AndroidEmulator emulator;
    private final Module module;
    private final UnidbgPointer buf;
    private long bufBase;        // scratch 64KB
    private final UnidbgPointer inPcm;
    private final UnidbgPointer outPcm;
    int fillCount = 0, checkCount = 0, rankCount = 0, encodeCount = 0;

    public L2hcHook(String soPath) {
        emulator = AndroidEmulatorBuilder.for64Bit()
                .setProcessName("com.huawei.l2hc.hook")
                .addBackendFactory(new com.github.unidbg.arm.backend.Unicorn2Factory(true))
                .build();
        Memory memory = emulator.getMemory();
        memory.setLibraryResolver(new AndroidResolver(23));
        module = emulator.loadLibrary(new File(soPath), true);
        buf = memory.malloc(0x20000, true).getPointer();
        bufBase = com.sun.jna.Pointer.nativeValue(buf);
        inPcm = memory.malloc(0x20000, true).getPointer();
        outPcm = memory.malloc(0x20000, true).getPointer();
    }

    private void dump(String tag, UnidbgPointer p, int words) {
        if (p == null) { System.out.println(tag + " NULL"); return; }
        StringBuilder sb = new StringBuilder(tag + ":");
        for (int i = 0; i < words; i++) {
            if (i % 8 == 0) sb.append(String.format("%n  +%03x: ", i*4));
            sb.append(String.format("%08x ", p.getInt(i*4)));
        }
        System.out.println(sb);
    }

    public void installHooks() {
        IHookZz hookZz = HookZz.getInstance(emulator);
        // FillMDCTZeroBand(entry 0x305f0): dump x0 config struct on first 3 calls
        hookZz.wrap(module.findSymbolByName("FillMDCTZeroBand", false),
            new WrapCallback<HookZzArm64RegisterContext>() {
                @Override public void preCall(Emulator<?> e, HookZzArm64RegisterContext ctx, HookEntryInfo info) {
                    fillCount++;
                    if (fillCount <= 3) {
                        Pointer x0 = ctx.getPointerArg(0);
                        System.out.printf("%n[FillMDCTZeroBand #%d] x0=%s x1=%d x2=%#x x3=%#x x4=%#x%n",
                            fillCount, x0, ctx.getIntArg(1), ctx.getLongArg(2), ctx.getLongArg(3), ctx.getLongArg(4));
                        dump("  config[x0]", UnidbgPointer.pointer(e, com.sun.jna.Pointer.nativeValue(x0)), 24); // 0x60
                    }
                }
                @Override public void postCall(Emulator<?> e, HookZzArm64RegisterContext ctx, HookEntryInfo info) {
                    if (fillCount <= 3) System.out.println("  [Fill return] x0=" + ctx.getLongArg(0));
                }
            });
        // CheckFillMDCTZeroBand(0x175b8): log first 12 decisions
        hookZz.wrap(module.findSymbolByName("CheckFillMDCTZeroBand", false),
            new WrapCallback<HookZzArm64RegisterContext>() {
                @Override public void preCall(Emulator<?> e, HookZzArm64RegisterContext ctx, HookEntryInfo info) {
                    checkCount++;
                    if (checkCount <= 12)
                        System.out.printf("  [CheckFill #%d] x0=%d x1=%d x2=%d x3=%#x%n",
                            checkCount, ctx.getIntArg(0), ctx.getIntArg(1), ctx.getIntArg(2), ctx.getLongArg(3));
                }
                @Override public void postCall(Emulator<?> e, HookZzArm64RegisterContext ctx, HookEntryInfo info) {
                    if (checkCount <= 12) System.out.println("     -> ret=" + ctx.getLongArg(0));
                }
            });
        hookZz.wrap(module.findSymbolByName("RankBandMDCTRes", false),
            new WrapCallback<HookZzArm64RegisterContext>() {
                @Override public void preCall(Emulator<?> e, HookZzArm64RegisterContext ctx, HookEntryInfo info) {
                    rankCount++;
                }
            });
        hookZz.wrap(module.findSymbolByName("EncodeMDCT", false),
            new WrapCallback<HookZzArm64RegisterContext>() {
                @Override public void preCall(Emulator<?> e, HookZzArm64RegisterContext ctx, HookEntryInfo info) {
                    encodeCount++;
                }
            });
    }

    public void runEncode(int rate, int N, int br, byte[] pcm) {
        UnidbgPointer params = (UnidbgPointer) buf.share(0x0000);
        params.setInt(0, rate); params.setShort(4,(short)24); params.setShort(6,(short)2);
        params.setShort(8,(short)N); params.setShort(10,(short)br);
        params.setShort(12,(short)0); params.setShort(14,(short)0);
        Symbol gs=module.findSymbolByName("AudioL2hcEncGetSize",false);
        Symbol ini=module.findSymbolByName("AudioL2hcEncInit",false);
        Symbol sp=module.findSymbolByName("AudioL2hcEncSetParam",false);
        Symbol ap=module.findSymbolByName("AudioL2hcEncApply",false);
        UnidbgPointer sizePtr=(UnidbgPointer) buf.share(0x100); gs.call(emulator,sizePtr);
        int sz=sizePtr.getInt(0);
        UnidbgPointer stateBlock=emulator.getMemory().malloc((sz+63)&~63,true).getPointer();
        UnidbgPointer stateOut=(UnidbgPointer) buf.share(0x200);
        int rci=ini.call(emulator,stateOut,stateBlock,sz).intValue();
        int rcs=sp.call(emulator,stateOut.getLong(0),params).intValue();
        System.out.println("GetSize="+sz+" Init="+rci+" SetParam="+rcs);
        UnidbgPointer io=(UnidbgPointer) buf.share(0x300);
        inPcm.write(0, pcm, 0, pcm.length);
        io.setLong(0,inPcm.peer); io.setInt(8,pcm.length);
        io.setLong(0x10,outPcm.peer); io.setInt(0x18,0x10000);
        System.out.printf("ptrs: in=%#x out=%#x io=%#x state=%#x%n", inPcm.peer, outPcm.peer, io.peer, stateOut.getLong(0));
        int rca=ap.call(emulator,stateOut.getLong(0),io).intValue();
        int ob = io.getInt(0x18);
        System.out.printf("%nApply rc=%d out_bytes=%d | EncodeMDCT=%d FillMDCTZeroBand=%d CheckFill=%d RankBand=%d%n",
            rca, ob, encodeCount, fillCount, checkCount, rankCount);
        if (rca==0 && ob>0) {
            byte[] frame = outPcm.getByteArray(0, ob);
            StringBuilder hx = new StringBuilder();
            for (byte b : frame) hx.append(String.format("%02x", b));
            System.out.println("FRAME_MD5=" + md5(outPcm, ob));
            System.out.println("FRAME_HEX=" + hx.substring(0, Math.min(64, hx.length())));
            if (System.getProperty("frameout") != null) {
                try { java.nio.file.Files.write(java.nio.file.Paths.get(System.getProperty("frameout")), frame); }
                catch (Exception e) { System.out.println("SAVE_ERR=" + e); }
            }
        }
    }

    private String md5(UnidbgPointer p, int n) {
        try {
            byte[] d = p.getByteArray(0, n);
            java.security.MessageDigest md = java.security.MessageDigest.getInstance("MD5");
            byte[] h = md.digest(d);
            StringBuilder sb = new StringBuilder();
            for (byte b : h) sb.append(String.format("%02x", b & 0xff));
            return sb.toString();
        } catch (Exception e) { return "ERR:" + e; }
    }

    public static void main(String[] args) throws Exception {
        if (args.length<1){System.err.println("usage: L2hcHook <so> [rate frame br]");System.exit(2);}
        L2hcHook h=new L2hcHook(args[0]);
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
