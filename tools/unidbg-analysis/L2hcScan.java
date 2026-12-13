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

public class L2hcScan extends AbstractJni {
    private final AndroidEmulator emulator;
    private final Module module;
    private final UnidbgPointer buf, inPcm, outPcm, stateBlock;
    private int stateSize = 0;
    private int scanCount = 0;
    private final List<String> scaleCandidates = new ArrayList<String>();

    public L2hcScan(String soPath) {
        emulator = AndroidEmulatorBuilder.for64Bit()
                .setProcessName("com.huawei.l2hc.scan")
                .addBackendFactory(new com.github.unidbg.arm.backend.Unicorn2Factory(true))
                .build();
        Memory memory = emulator.getMemory();
        memory.setLibraryResolver(new AndroidResolver(23));
        module = emulator.loadLibrary(new File(soPath), true);
        buf = memory.malloc(0x20000, true).getPointer();
        inPcm = memory.malloc(0x20000, true).getPointer();
        outPcm = memory.malloc(0x20000, true).getPointer();
        stateBlock = memory.malloc(0x20000, true).getPointer();
    }

    public void installHooks() {
        IHookZz hz = HookZz.getInstance(emulator);
        // After UpdateBandIdAndSF, scan state block for 32-int16 arrays in [-8,23]
        hz.wrap(module.findSymbolByName("UpdateBandIdAndSF", false),
            new WrapCallback<HookZzArm64RegisterContext>() {
                @Override public void preCall(Emulator<?> e, HookZzArm64RegisterContext ctx, HookEntryInfo info) { }
                @Override public void postCall(Emulator<?> e, HookZzArm64RegisterContext ctx, HookEntryInfo info) {
                    scanCount++;
                    if (scanCount > 2) return; // only first 2 channels
                    byte[] st = stateBlock.getByteArray(0, stateSize);
                    // scan every 2-byte aligned offset for 32 consecutive int16 in [-8,23]
                    for (int off = 0; off + 64 <= st.length; off += 2) {
                        boolean ok = true;
                        int nonzero = 0, mn = 99, mx = -99;
                        for (int i = 0; i < 32; i++) {
                            int v = (st[off+i*2] & 0xff) | ((short)(st[off+i*2+1] & 0xff) << 8);
                            short sv = (short) v;
                            if (sv < -8 || sv > 23) { ok = false; break; }
                            if (sv != 0) nonzero++;
                            if (sv < mn) mn = sv;
                            if (sv > mx) mx = sv;
                        }
                        if (ok && nonzero >= 16 && (mx-mn) > 5) {
                            StringBuilder vals = new StringBuilder();
                            for (int i = 0; i < 32; i++) {
                                int v = (st[off+i*2] & 0xff) | ((short)(st[off+i*2+1] & 0xff) << 8);
                                vals.append((short)v).append(",");
                            }
                            scaleCandidates.add("scan#" + scanCount + " off=0x" + Integer.toHexString(off) + " :" + vals);
                            if (scaleCandidates.size() > 40) return;
                        }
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
        stateSize=sizePtr.getInt(0);
        UnidbgPointer stateOut=(UnidbgPointer)buf.share(0x200);
        int ri=ini.call(emulator,stateOut,stateBlock,stateSize).intValue();
        int rs=sp.call(emulator,stateOut.getLong(0),params).intValue();
        System.out.printf("GetSize=%d Init=%d SetParam=%d%n", stateSize, ri, rs);
        UnidbgPointer io=(UnidbgPointer)buf.share(0x300);
        inPcm.write(0,pcm,0,pcm.length);
        io.setLong(0,inPcm.peer); io.setInt(8,pcm.length);
        io.setLong(0x10,outPcm.peer); io.setInt(0x18,0x10000);
        int rc=ap.call(emulator,stateOut.getLong(0),io).intValue();
        System.out.printf("Apply rc=%d out_bytes=%d scans=%d%n", rc, io.getInt(0x18), scanCount);
        System.out.println("=== scale factor candidates (32 int16 in [-8,23]) ===");
        for (String s : scaleCandidates) System.out.println(s);
    }

    public static void main(String[] args) throws Exception {
        L2hcScan h = new L2hcScan(args[0]);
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
