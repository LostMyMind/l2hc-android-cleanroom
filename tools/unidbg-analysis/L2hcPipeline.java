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

// Hook Mdct output and QuantMDCT input in the SAME encode call chain.
// Mdct(x0=out, x1=win_in, x2=config); QuantMDCT(x0=spec,...).
// Compare Mdct output vs QuantMDCT spec input to find the intermediate transform.
public class L2hcPipeline extends AbstractJni {
    private final AndroidEmulator emulator;
    private final Module module;
    private final UnidbgPointer buf, inPcm, outPcm;
    private int mdctN=0, quantN=0;
    private long curSpec=0, curBd=0, curScale=0, curBnds=0;

    public L2hcPipeline(String soPath) {
        emulator = AndroidEmulatorBuilder.for64Bit()
                .setProcessName("com.huawei.l2hc.pipeline")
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
        // Mdct: output at x0, win_in at x1
        final long[] mdctOut={0}, mdctIn={0};
        hz.wrap(module.findSymbolByName("Mdct", false), new WrapCallback<HookZzArm64RegisterContext>() {
            @Override public void preCall(Emulator<?> e, HookZzArm64RegisterContext ctx, HookEntryInfo info) {
                mdctN++; mdctOut[0]=ctx.getLongArg(0); mdctIn[0]=ctx.getLongArg(1);
            }
            @Override public void postCall(Emulator<?> e, HookZzArm64RegisterContext ctx, HookEntryInfo info) {
                if (mdctN>2) return;
                UnidbgPointer o=UnidbgPointer.pointer(e,mdctOut[0]);
                UnidbgPointer i=UnidbgPointer.pointer(e,mdctIn[0]);
                if(o!=null){StringBuilder s=new StringBuilder("MDCTOUT#"+mdctN+":");for(int k=0;k<960;k++)s.append(String.format("%.1f,",o.getFloat(k*4)));System.out.println(s);}
                if(i!=null){StringBuilder s=new StringBuilder("MDCTIN#"+mdctN+":");for(int k=0;k<1920;k++)s.append(String.format("%.1f,",i.getFloat(k*4)));System.out.println(s);}
            }
        });
        // QuantMDCT: spec input at x0 (preCall, before any in-place change)
        hz.wrap(module.findSymbolByName("QuantMDCT", false), new WrapCallback<HookZzArm64RegisterContext>() {
            @Override public void preCall(Emulator<?> e, HookZzArm64RegisterContext ctx, HookEntryInfo info) {
                quantN++;
                if (quantN>12) return;
                curSpec=ctx.getLongArg(0); curBd=ctx.getLongArg(1); curScale=ctx.getLongArg(2); curBnds=ctx.getLongArg(3);
                long spec=ctx.getLongArg(0);
                if (quantN == 4) {
                    long bdp=ctx.getLongArg(1);
                    UnidbgPointer bp2=UnidbgPointer.pointer(e,bdp);
                    if(bp2!=null){StringBuilder bs=new StringBuilder("BD4:");for(int k=0;k<32;k++)bs.append(bp2.getShort(k*2)).append(",");System.out.println(bs);}
                    long scl=ctx.getLongArg(2);
                    UnidbgPointer sp2=UnidbgPointer.pointer(e,scl);
                    if(sp2!=null){StringBuilder ss=new StringBuilder("QSCALE4:");for(int k=0;k<32;k++)ss.append(sp2.getShort(k*2)).append(",");System.out.println(ss);}
                }
                if (quantN >= 1 && quantN <= 6) {
                    long bnds=ctx.getLongArg(3);
                    UnidbgPointer bp=UnidbgPointer.pointer(e,bnds);
                    if(bp!=null){long qp=bp.getLong(0);UnidbgPointer qptr=UnidbgPointer.pointer(e,qp);
                        if(qptr!=null){StringBuilder sq=new StringBuilder("PQ#"+quantN+":");for(int k=0;k<960;k++)sq.append(qptr.getInt(k*4)).append(",");System.out.println(sq);}}
                }
                UnidbgPointer p=UnidbgPointer.pointer(e,spec);
                if(p!=null){StringBuilder s=new StringBuilder("QSPEC#"+quantN+":");for(int k=0;k<960;k++)s.append(String.format("%.1f,",p.getFloat(k*4)));System.out.println(s);}
            }
            @Override public void postCall(Emulator<?> e, HookZzArm64RegisterContext ctx, HookEntryInfo info) {
                if (quantN>6) return;
                UnidbgPointer bp=UnidbgPointer.pointer(e,curBnds);
                if(bp==null) return;
                long qp=bp.getLong(0); UnidbgPointer q=UnidbgPointer.pointer(e,qp);
                UnidbgPointer sp=UnidbgPointer.pointer(e,curSpec);
                UnidbgPointer bd=UnidbgPointer.pointer(e,curBd);
                UnidbgPointer sc=UnidbgPointer.pointer(e,curScale);
                if(q!=null&&sp!=null){StringBuilder sb=new StringBuilder("POSTQ#"+quantN+":");for(int k=0;k<960;k++)sb.append(q.getInt(k*4)).append(",");
                    if(bd!=null){StringBuilder x=new StringBuilder("|BDFULL:");for(int b=0;b<32;b++)x.append(bd.getShort(b*2)).append(",");sb.append(x);}
                    if(sc!=null){StringBuilder x=new StringBuilder("|QSFULL:");for(int b=0;b<32;b++)x.append(sc.getShort(b*2)).append(",");sb.append(x);}
                    if(bd!=null)sb.append("|BD:").append(bd.getShort(0));
                    if(sc!=null)sb.append("|QS:").append(sc.getShort(0));
                    if(quantN==1||quantN==5){StringBuilder fs=new StringBuilder("|SPECFULL:");for(int k=0;k<960;k++)fs.append(String.format("%.1f,",sp.getFloat(k*4)));sb.append(fs);}
                    System.out.println(sb);}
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
        long statePtr=stateOut.getLong(0);
        int rc=ap.call(emulator,statePtr,io).intValue();
        System.out.println("PIPELINE mdctCalls="+mdctN+" quantCalls="+quantN+" rc="+rc);
        // dump psy array at state+0x1018 (CalcPsyScale input)
        UnidbgPointer stp=(UnidbgPointer)emulator.getMemory().pointer(statePtr);
        StringBuilder psy=new StringBuilder("PSYIN:");
        for(int k=0;k<8;k++) psy.append(stp.getShort(0x1018+k*2)).append(",");
        System.out.println(psy);
        StringBuilder gf=new StringBuilder("STATEF:");
        for(int off : new int[]{0xda,0x109a,0x1012,0xec}) gf.append(off+"="+stp.getShort(off)).append(",");
        System.out.println(gf);
    }

    public static void main(String[] args) throws Exception {
        L2hcPipeline h = new L2hcPipeline(args[0]);
        h.installHooks();
        int rate=args.length>1?Integer.parseInt(args[1]):96000;
        int N=args.length>2?Integer.parseInt(args[2]):960;
        byte[] pcm=new byte[N*2*3];
        boolean s2=args.length>3&&args[3].equals("2");
        for(int i=0;i<N;i++){
            double t=(double)i/rate;
            double f1=Double.parseDouble(System.getenv().getOrDefault("F1","440"));
            double f2=Double.parseDouble(System.getenv().getOrDefault("F2","1200"));
            double a1=Double.parseDouble(System.getenv().getOrDefault("A1","0.5"));
            double a2=Double.parseDouble(System.getenv().getOrDefault("A2","0.3"));
            double sl=Math.sin(2*Math.PI*f1*t)*a1+Math.sin(2*Math.PI*f2*t)*a2;
            double sr=Math.cos(2*Math.PI*f1*t)*a1+Math.cos(2*Math.PI*f2*0.8)*a2;
            int vl=(int)(sl*8388600.0),vr=(int)(sr*8388600.0);
            pcm[i*6]=(byte)vl;pcm[i*6+1]=(byte)(vl>>8);pcm[i*6+2]=(byte)(vl>>16);
            pcm[i*6+3]=(byte)vr;pcm[i*6+4]=(byte)(vr>>8);pcm[i*6+5]=(byte)(vr>>16);
        }
        h.runEncode(rate,N,320,pcm);
        h.emulator.close();
    }
}
