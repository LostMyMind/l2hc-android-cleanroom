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
import java.io.ByteArrayOutputStream;

/** Hook Huawei L2HC gain/MS decision functions and dump output frames. */
public class L2hcDecisionProbe extends AbstractJni {
    private final AndroidEmulator emulator;
    private final Module module;
    private final UnidbgPointer buf, inPcm, outPcm;
    private int frame = 0, objN = 0, msN = 0;

    public L2hcDecisionProbe(String so) {
        emulator = AndroidEmulatorBuilder.for64Bit().setProcessName("com.h.decision")
                .addBackendFactory(new com.github.unidbg.arm.backend.Unicorn2Factory(true)).build();
        Memory m = emulator.getMemory();
        m.setLibraryResolver(new AndroidResolver(23));
        module = emulator.loadLibrary(new File(so), true);
        buf = m.malloc(0x20000, true).getPointer();
        inPcm = m.malloc(0x20000, true).getPointer();
        outPcm = m.malloc(0x20000, true).getPointer();
    }

    private static String ptrInfo(Emulator<?> e, long v) {
        UnidbgPointer p = UnidbgPointer.pointer(e, v);
        if (p == null) return "null";
        StringBuilder sb = new StringBuilder("[");
        try {
            for (int i = 0; i < 8; i++) sb.append(p.getInt(i * 4)).append(',');
        } catch (Throwable t) { sb.append("ERR"); }
        sb.append(']');
        return sb.toString();
    }

    public void installHooks() {
        IHookZz hz = HookZz.getInstance(emulator);
        hz.wrap(module.findSymbolByName("ObjSignalJudge", false), new WrapCallback<HookZzArm64RegisterContext>() {
            private long[] a = new long[8];
            @Override public void preCall(Emulator<?> e, HookZzArm64RegisterContext c, HookEntryInfo i) {
                objN++;
                for (int k = 0; k < 8; k++) a[k] = c.getLongArg(k);
                StringBuilder sb = new StringBuilder("OBJ#" + objN + ":");
                for (int k = 0; k < 8; k++) {
                    if (k > 0) sb.append(' ');
                    sb.append('x').append(k).append('=').append(Long.toHexString(a[k]));
                    if (a[k] > 0x10000 && a[k] < 0x700000000000L) sb.append(ptrInfo(e, a[k]));
                }
                System.out.println(sb);
            }
            @Override public void postCall(Emulator<?> e, HookZzArm64RegisterContext c, HookEntryInfo i) {
                long ret = c.getLongArg(0);
                System.out.println("OBJRET#" + objN + "=" + Long.toHexString(ret));
                UnidbgPointer rp = UnidbgPointer.pointer(e, ret);
                if (rp != null) {
                    StringBuilder si = new StringBuilder("OBJRI#" + objN + ":");
                    StringBuilder sf = new StringBuilder("OBJSF#" + objN + ":");
                    try {
                        for (int k = 0; k < 64; k++) {
                            si.append(rp.getInt(k * 4)).append(',');
                            sf.append(String.format("%.3f,", rp.getFloat(k * 4)));
                        }
                    } catch (Throwable t) { si.append("ERR"); sf.append("ERR"); }
                    System.out.println(si);
                    System.out.println(sf);
                }
            }
        });
        hz.wrap(module.findSymbolByName("UpdatePsyQuantScaleQuater", false), new WrapCallback<HookZzArm64RegisterContext>() {
            private long qsPtr = 0, psyPtr = 0, ctrlPtr = 0;
            private String arr(Emulator<?> e, long p, int n) {
                UnidbgPointer q = UnidbgPointer.pointer(e, p);
                if (q == null) return "NULL";
                StringBuilder sb = new StringBuilder();
                try { for (int i = 0; i < n; i++) sb.append(q.getShort(i * 2)).append(','); }
                catch (Throwable t) { sb.append("ERR"); }
                return sb.toString();
            }
            @Override public void preCall(Emulator<?> e, HookZzArm64RegisterContext c, HookEntryInfo i) {
                qsPtr = c.getLongArg(0); psyPtr = c.getLongArg(1); ctrlPtr = c.getLongArg(2);
            }
            @Override public void postCall(Emulator<?> e, HookZzArm64RegisterContext c, HookEntryInfo i) {
                UnidbgPointer ctrl = UnidbgPointer.pointer(e, ctrlPtr);
                if (ctrl == null) { System.out.println("UPSQ:CTRL_NULL"); return; }
                int nb = ctrl.getShort(0);
                long bd = 0;
                try { bd = ctrl.getLong(8); } catch (Throwable t) {}
                System.out.println("UPSQ nb=" + nb + " QS=" + arr(e, qsPtr, nb) + " BD=" + arr(e, bd, nb));
            }
        });
        hz.wrap(module.findSymbolByName("BandwidthDetection", false), new WrapCallback<HookZzArm64RegisterContext>() {
            private long[] a = new long[8];
            @Override public void preCall(Emulator<?> e, HookZzArm64RegisterContext c, HookEntryInfo i) {
                for (int k = 0; k < 8; k++) a[k] = c.getLongArg(k);
            }
            @Override public void postCall(Emulator<?> e, HookZzArm64RegisterContext c, HookEntryInfo i) {
                System.out.println("BWDET args=" + Long.toHexString(a[0]) + "," + Long.toHexString(a[1]) + "," + Long.toHexString(a[2]) + " ret=" + c.getLongArg(0));
            }
        });
        hz.wrap(module.findSymbolByName("BandwidthLimit", false), new WrapCallback<HookZzArm64RegisterContext>() {
            private long[] a = new long[8];
            @Override public void preCall(Emulator<?> e, HookZzArm64RegisterContext c, HookEntryInfo i) {
                for (int k = 0; k < 8; k++) a[k] = c.getLongArg(k);
            }
            @Override public void postCall(Emulator<?> e, HookZzArm64RegisterContext c, HookEntryInfo i) {
                System.out.println("BWLIM args=" + Long.toHexString(a[0]) + "," + Long.toHexString(a[1]) + "," + Long.toHexString(a[2]) + "," + Long.toHexString(a[3]) + " ret=" + c.getLongArg(0));
            }
        });
        hz.wrap(module.findSymbolByName("CheckMS", false), new WrapCallback<HookZzArm64RegisterContext>() {
            private long[] a = new long[8];
            @Override public void preCall(Emulator<?> e, HookZzArm64RegisterContext c, HookEntryInfo i) {
                msN++;
                for (int k = 0; k < 8; k++) a[k] = c.getLongArg(k);
                StringBuilder sb = new StringBuilder("MS#" + msN + ":");
                for (int k = 0; k < 8; k++) {
                    if (k > 0) sb.append(' ');
                    sb.append('x').append(k).append('=').append(Long.toHexString(a[k]));
                    if (a[k] > 0x10000 && a[k] < 0x700000000000L) sb.append(ptrInfo(e, a[k]));
                }
                System.out.println(sb);
            }
            @Override public void postCall(Emulator<?> e, HookZzArm64RegisterContext c, HookEntryInfo i) {
                System.out.println("MSRET#" + msN + "=" + c.getLongArg(0));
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
        double f1=440,f2=1200,a1=0.5,a2=0.3,r1=440,r2=1200,b1=0.5,b2=0.3;
        if ("sig2".equals(mode)) { f1=330;f2=2500;a1=0.4;a2=0.25;r1=660;r2=1800;b1=0.35;b2=0.2; }
        for (int i=0;i<N;i++) {
            double t=(double)i/rate, sl, sr;
            if ("drum".equals(mode)) {
                double env=Math.pow(Math.max(0.0,Math.sin(2*Math.PI*2*t)),8.0);
                sl=Math.sin(2*Math.PI*60*t)*env*0.8+Math.sin(2*Math.PI*1000*t)*0.15;
                sr=sl*0.9;
            } else if ("noise".equals(mode)) {
                sl=(rnd.nextDouble()*2-1)*0.5; sr=(rnd.nextDouble()*2-1)*0.5;
            } else if ("sig2".equals(mode)) {
                sl=Math.sin(2*Math.PI*f1*t)*a1+Math.sin(2*Math.PI*f2*t)*a2;
                sr=Math.cos(2*Math.PI*r1*t)*b1+Math.cos(2*Math.PI*r2*t)*b2;
            } else {
                sl=Math.sin(2*Math.PI*f1*t)*a1+Math.sin(2*Math.PI*f2*t)*a2;
                sr=Math.cos(2*Math.PI*r1*t)*b1+Math.cos(2*Math.PI*r2*t)*b2;
            }
            put24(pcm,i,0,(int)(sl*8388600.0));
            put24(pcm,i,1,(int)(sr*8388600.0));
        }
    }

    public void run(int rate, int N, int br, int frames, String outPath, String mode) throws Exception {
        UnidbgPointer p=(UnidbgPointer)buf.share(0);
        p.setInt(0,rate); p.setShort(4,(short)24); p.setShort(6,(short)2);
        p.setShort(8,(short)N); p.setShort(10,(short)br);
        Symbol gs=module.findSymbolByName("AudioL2hcEncGetSize",false);
        Symbol ini=module.findSymbolByName("AudioL2hcEncInit",false);
        Symbol sp=module.findSymbolByName("AudioL2hcEncSetParam",false);
        Symbol ap=module.findSymbolByName("AudioL2hcEncApply",false);
        UnidbgPointer zp=(UnidbgPointer)buf.share(0x100); gs.call(emulator,zp); int sz=zp.getInt(0);
        UnidbgPointer blk=emulator.getMemory().malloc((sz+63)&~63,true).getPointer();
        UnidbgPointer st=(UnidbgPointer)buf.share(0x200); ini.call(emulator,st,blk,sz); sp.call(emulator,st.getLong(0),p);
        long state=st.getLong(0);
        byte[] pcm=new byte[N*2*3];
        UnidbgPointer io=(UnidbgPointer)buf.share(0x300);
        ByteArrayOutputStream all=new ByteArrayOutputStream();
        for (; frame<frames; frame++) {
            fill(mode,rate,N,frame,pcm);
            inPcm.write(0,pcm,0,pcm.length);
            io.setLong(0,inPcm.peer); io.setInt(8,pcm.length);
            io.setLong(0x10,outPcm.peer); io.setInt(0x18,0x10000);
            int rc=ap.call(emulator,state,io).intValue();
            int nb=io.getInt(0x18);
            byte[] out=new byte[nb]; outPcm.read(0,out,0,nb); all.write(out);
            System.out.println("FRAMEBYTES#"+frame+" rc="+rc+" bytes="+nb);
        }
        java.io.FileOutputStream fos=new java.io.FileOutputStream(outPath); fos.write(all.toByteArray()); fos.close();
    }

    public static void main(String[] a) throws Exception {
        L2hcDecisionProbe h=new L2hcDecisionProbe(a[0]);
        h.installHooks();
        String mode=a.length>5?a[5]:"sig1";
        h.run(Integer.parseInt(a[2]),Integer.parseInt(a[3]),320,Integer.parseInt(a[4]),a[1],mode);
        h.emulator.close();
    }
}
