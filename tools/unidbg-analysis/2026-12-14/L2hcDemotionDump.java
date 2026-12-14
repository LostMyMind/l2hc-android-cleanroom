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

// Dump exact inputs and outputs of UpdatePsyQuantScaleQuater.
public class L2hcDemotionDump extends AbstractJni {
    private final AndroidEmulator emulator;
    private final Module module;
    private final UnidbgPointer buf, inPcm, outPcm;
    private int dumpCalls;
    private long statePtr;

    public L2hcDemotionDump(String soPath) {
        emulator = AndroidEmulatorBuilder.for64Bit()
                .setProcessName("com.huawei.l2hc.demotion")
                .addBackendFactory(new com.github.unidbg.arm.backend.Unicorn2Factory(true))
                .build();
        Memory memory = emulator.getMemory();
        memory.setLibraryResolver(new AndroidResolver(23));
        module = emulator.loadLibrary(new File(soPath), true);
        buf = memory.malloc(0x20000, true).getPointer();
        inPcm = memory.malloc(0x20000, true).getPointer();
        outPcm = memory.malloc(0x20000, true).getPointer();
    }

    private static String arr(UnidbgPointer p, int n) {
        if (p == null) return "NULL";
        StringBuilder sb = new StringBuilder();
        for (int i = 0; i < n; i++) {
            if (i > 0) sb.append(',');
            sb.append(p.getShort(i * 2));
        }
        return sb.toString();
    }

    public void installHooks() {
        IHookZz hz = HookZz.getInstance(emulator);
        final long[] qsPtr = {0}, psyPtr = {0}, bdPtr = {0}, widthPtr = {0}, ctrlPtr = {0};
        hz.wrap(module.findSymbolByName("CountBitsRough", false),
            new WrapCallback<HookZzArm64RegisterContext>() {
                @Override public void preCall(Emulator<?> e, HookZzArm64RegisterContext ctx, HookEntryInfo info) {}
                @Override public void postCall(Emulator<?> e, HookZzArm64RegisterContext ctx, HookEntryInfo info) {
                    System.out.println("ROUGHRESULT " + ctx.getLongArg(0));
                }
            });
        hz.wrap(module.base + 0x20310L,
            new WrapCallback<HookZzArm64RegisterContext>() {
                @Override public void preCall(Emulator<?> e, HookZzArm64RegisterContext ctx, HookEntryInfo info) {
                    System.out.println("ROUGHTARGET " + ctx.getXInt(8));
                }
                @Override public void postCall(Emulator<?> e, HookZzArm64RegisterContext ctx, HookEntryInfo info) {}
            });
        hz.wrap(module.base + 0x204d4L,
            new WrapCallback<HookZzArm64RegisterContext>() {
                @Override public void preCall(Emulator<?> e, HookZzArm64RegisterContext ctx, HookEntryInfo info) {
                    System.out.println("EXACTTARGET " + ctx.getXInt(9));
                }
                @Override public void postCall(Emulator<?> e, HookZzArm64RegisterContext ctx, HookEntryInfo info) {}
            });
        hz.wrap(module.base + 0x204c0L,
            new WrapCallback<HookZzArm64RegisterContext>() {
                @Override public void preCall(Emulator<?> e, HookZzArm64RegisterContext ctx, HookEntryInfo info) {
                    System.out.printf("LOOPCHK bits=%d target=%d gain=%d frac=%d%n",
                            ctx.getXInt(27), ctx.getStackPointer().getInt(0x14),
                            (short) ctx.getXInt(29 > 0 ? 19 : 19), ctx.getXInt(8));
                }
                @Override public void postCall(Emulator<?> e, HookZzArm64RegisterContext ctx, HookEntryInfo info) {}
            });
        hz.wrap(module.findSymbolByName("EncodeMDCT", false),
            new WrapCallback<HookZzArm64RegisterContext>() {
                @Override public void preCall(Emulator<?> e, HookZzArm64RegisterContext ctx, HookEntryInfo info) {
                    System.out.println("MDCT_TARGET " + ctx.getStackPointer().getInt(0x134));
                }
                @Override public void postCall(Emulator<?> e, HookZzArm64RegisterContext ctx, HookEntryInfo info) {}
            });
        hz.wrap(module.findSymbolByName("CountBitsExact", false),
            new WrapCallback<HookZzArm64RegisterContext>() {
                @Override public void preCall(Emulator<?> e, HookZzArm64RegisterContext ctx, HookEntryInfo info) {
                    System.out.println("CBFROM " + Long.toHexString(ctx.getLR() - module.base));
                }
                @Override public void postCall(Emulator<?> e, HookZzArm64RegisterContext ctx, HookEntryInfo info) {
                    System.out.println("CBRESULT " + ctx.getLongArg(0));
                }
            });
        hz.wrap(module.findSymbolByName("CalcPsyScale", false),
            new WrapCallback<HookZzArm64RegisterContext>() {
                @Override public void preCall(Emulator<?> e, HookZzArm64RegisterContext ctx, HookEntryInfo info) {
                    System.out.println("PSYCALL add=" + ctx.getIntArg(1));
                }
                @Override public void postCall(Emulator<?> e, HookZzArm64RegisterContext ctx, HookEntryInfo info) {}
            });
        hz.wrap(module.findSymbolByName("UpdatePsyQuantScaleQuater", false),
            new WrapCallback<HookZzArm64RegisterContext>() {
                @Override public void preCall(Emulator<?> e, HookZzArm64RegisterContext ctx, HookEntryInfo info) {
                    dumpCalls++;
                    if (dumpCalls > 40) return;
                    qsPtr[0] = ctx.getLongArg(0);
                    psyPtr[0] = ctx.getLongArg(1);
                    ctrlPtr[0] = ctx.getLongArg(2);
                    UnidbgPointer ctrl = UnidbgPointer.pointer(e, ctrlPtr[0]);
                    if (ctrl == null) { System.out.println("DM#" + dumpCalls + " CTRL_NULL"); return; }
                    bdPtr[0] = ctrl.getLong(8);
                    widthPtr[0] = ctrl.getLong(0x10);
                    int nb = ctrl.getShort(0);
                    int budgetParam = ctrl.getShort(0x18);
                    int flag = ctrl.getShort(0x1a);
                    System.out.printf("DM#%d PRE nb=%d budgetParam=%d flag=%d ctrl=%x bd=%x width=%x psy=%x qs=%x%n",
                            dumpCalls, nb, budgetParam, flag, ctrlPtr[0], bdPtr[0], widthPtr[0], qsPtr[0], psyPtr[0]);
                    System.out.println("DM#" + dumpCalls + " BD:" + arr(UnidbgPointer.pointer(e, bdPtr[0]), nb));
                    System.out.println("DM#" + dumpCalls + " WD:" + arr(UnidbgPointer.pointer(e, widthPtr[0]), nb));
                    System.out.println("DM#" + dumpCalls + " PSY:" + arr(UnidbgPointer.pointer(e, psyPtr[0]), nb));
                    System.out.println("DM#" + dumpCalls + " QS0:" + arr(UnidbgPointer.pointer(e, qsPtr[0]), nb));
                }
                @Override public void postCall(Emulator<?> e, HookZzArm64RegisterContext ctx, HookEntryInfo info) {
                    if (dumpCalls > 40) return;
                    int nb = 32;
                    UnidbgPointer c = UnidbgPointer.pointer(e, ctrlPtr[0]);
                    if (c != null) nb = c.getShort(0);
                    System.out.println("DM#" + dumpCalls + " QS1:" + arr(UnidbgPointer.pointer(e, qsPtr[0]), nb));
                    System.out.println("DM#" + dumpCalls + " BD1:" + arr(UnidbgPointer.pointer(e, bdPtr[0]), nb));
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
        statePtr = stateOut.getLong(0);
        sp.call(emulator,stateOut.getLong(0),params);
        UnidbgPointer io=(UnidbgPointer)buf.share(0x300);
        inPcm.write(0,pcm,0,pcm.length);
        io.setLong(0,inPcm.peer); io.setInt(8,pcm.length);
        io.setLong(0x10,outPcm.peer); io.setInt(0x18,0x10000);
        int rc=ap.call(emulator,stateOut.getLong(0),io).intValue();
        UnidbgPointer stp = UnidbgPointer.pointer(emulator, statePtr);
        System.out.printf("Apply rc=%d demotion_calls=%d state=%x state_0xec=%d%n", rc, dumpCalls, statePtr, stp == null ? -1 : stp.getInt(0xec));
    }

    public static void main(String[] args) throws Exception {
        L2hcDemotionDump h = new L2hcDemotionDump(args[0]);
        h.installHooks();
        int rate=args.length>1?Integer.parseInt(args[1]):96000;
        int N=args.length>2?Integer.parseInt(args[2]):960;
        byte[] pcm=new byte[N*2*3];
        for(int i=0;i<N;i++){
            double t=(double)i/rate;
            if("2".equals(System.getenv().getOrDefault("SIGMODE","0"))){
                double sl=Math.sin(2*Math.PI*330*t)*0.4+Math.sin(2*Math.PI*2500*t)*0.25;
                double sr=Math.cos(2*Math.PI*660*t)*0.35+Math.cos(2*Math.PI*1800*t)*0.2;
                int vl=(int)(sl*8388600),vr=(int)(sr*8388600);
                pcm[i*6]=(byte)vl;pcm[i*6+1]=(byte)(vl>>8);pcm[i*6+2]=(byte)(vl>>16);
                pcm[i*6+3]=(byte)vr;pcm[i*6+4]=(byte)(vr>>8);pcm[i*6+5]=(byte)(vr>>16);
                continue;
            }
            double f1=Double.parseDouble(System.getenv().getOrDefault("F1","440"));
            double f2=Double.parseDouble(System.getenv().getOrDefault("F2","1200"));
            double a1=Double.parseDouble(System.getenv().getOrDefault("A1","0.5"));
            double a2=Double.parseDouble(System.getenv().getOrDefault("A2","0.3"));
            double sl=Math.sin(2*Math.PI*f1*t)*a1+Math.sin(2*Math.PI*f2*t)*a2;
            double sr=Math.cos(2*Math.PI*f1*t)*a1+Math.cos(2*Math.PI*f2*t)*a2;
            int vl=(int)(sl*8388600.0),vr=(int)(sr*8388600.0);
            pcm[i*6]=(byte)vl;pcm[i*6+1]=(byte)(vl>>8);pcm[i*6+2]=(byte)(vl>>16);
            pcm[i*6+3]=(byte)vr;pcm[i*6+4]=(byte)(vr>>8);pcm[i*6+5]=(byte)(vr>>16);
        }
        h.runEncode(rate,N,brOrDefault(),pcm);
    }

    private static int brOrDefault() {
        String s = System.getenv("BR");
        return s == null ? 320 : Integer.parseInt(s);
    }
}
