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
import java.io.PrintWriter;

public class L2hcSmoothIO extends AbstractJni {
    private final AndroidEmulator emulator; private final Module module;
    private final UnidbgPointer buf, inPcm, outPcm;
    private int call;
    private final String tag;

    public L2hcSmoothIO(String soPath, String tag) {
        this.tag = tag;
        emulator=AndroidEmulatorBuilder.for64Bit().setProcessName("p.smoothio")
            .addBackendFactory(new com.github.unidbg.arm.backend.Unicorn2Factory(true)).build();
        Memory memory=emulator.getMemory(); memory.setLibraryResolver(new AndroidResolver(23));
        module=emulator.loadLibrary(new File(soPath),true);
        buf=memory.malloc(0x20000,true).getPointer(); inPcm=memory.malloc(0x20000,true).getPointer(); outPcm=memory.malloc(0x20000,true).getPointer();
    }

    private void dump(UnidbgPointer p, String phase) {
        StringBuilder sb=new StringBuilder();
        for(int k=0;k<960;k++) {
            if(k>0) sb.append(',');
            sb.append(String.format("%.6f", p.getFloat(k*4)));
        }
        try { PrintWriter w=new PrintWriter("/tmp/smooth_"+tag+"_"+phase+"_"+call+".csv"); w.println(sb); w.close(); } catch(Exception ex) { ex.printStackTrace(); }
    }

    public void installHooks() {
        IHookZz hz=HookZz.getInstance(emulator);
        hz.wrap(module.base + 0x1e00cL, new WrapCallback<HookZzArm64RegisterContext>(){
            public void preCall(Emulator<?> e, HookZzArm64RegisterContext c, HookEntryInfo i){
                call++;
                dump(c.getPointerArg(0), "in");
            }
            public void postCall(Emulator<?> e, HookZzArm64RegisterContext c, HookEntryInfo i){
                dump(c.getPointerArg(0), "out");
            }
        });
    }

    public void runEncode(int rate,int N,int br,byte[] pcm){
        UnidbgPointer p=(UnidbgPointer)buf.share(0);p.setInt(0,rate);p.setShort(4,(short)24);p.setShort(6,(short)2);p.setShort(8,(short)N);p.setShort(10,(short)br);
        Symbol gs=module.findSymbolByName("AudioL2hcEncGetSize",false),ini=module.findSymbolByName("AudioL2hcEncInit",false),sp=module.findSymbolByName("AudioL2hcEncSetParam",false),ap=module.findSymbolByName("AudioL2hcEncApply",false);
        UnidbgPointer zp=(UnidbgPointer)buf.share(0x100);gs.call(emulator,zp);int sz=zp.getInt(0);
        UnidbgPointer blk=emulator.getMemory().malloc((sz+63)&~63,true).getPointer();
        UnidbgPointer st=(UnidbgPointer)buf.share(0x200);ini.call(emulator,st,blk,sz);sp.call(emulator,st.getLong(0),p);
        UnidbgPointer io=(UnidbgPointer)buf.share(0x300);inPcm.write(0,pcm,0,pcm.length);io.setLong(0,inPcm.peer);io.setInt(8,pcm.length);io.setLong(0x10,outPcm.peer);io.setInt(0x18,0x10000);ap.call(emulator,st.getLong(0),io);
        System.out.println("CALLS="+call);
    }

    public static void main(String[] a)throws Exception{
        String tag=a.length>2?a[2]:"s1";
        L2hcSmoothIO h=new L2hcSmoothIO(a[0],tag); h.installHooks();
        int rate=96000,N=960;byte[] pcm=new byte[N*2*3];
        double f1=Double.parseDouble(System.getenv().getOrDefault("F1","440"));
        double a1=Double.parseDouble(System.getenv().getOrDefault("A1","0.5"));
        double f2=Double.parseDouble(System.getenv().getOrDefault("F2","1200"));
        double a2=Double.parseDouble(System.getenv().getOrDefault("A2","0.3"));
        double g1=Double.parseDouble(System.getenv().getOrDefault("G1",String.valueOf(f1)));
        double b1=Double.parseDouble(System.getenv().getOrDefault("B1",String.valueOf(a1)));
        double g2=Double.parseDouble(System.getenv().getOrDefault("G2",String.valueOf(f2)));
        double b2=Double.parseDouble(System.getenv().getOrDefault("B2",String.valueOf(a2)));
        for(int i=0;i<N;i++){double t=(double)i/rate;
            int vl=(int)((Math.sin(2*Math.PI*f1*t)*a1+Math.sin(2*Math.PI*f2*t)*a2)*8388600.0);
            int vr=(int)((Math.cos(2*Math.PI*g1*t)*b1+Math.cos(2*Math.PI*g2*t)*b2)*8388600.0);
            pcm[i*6]=(byte)vl;pcm[i*6+1]=(byte)(vl>>8);pcm[i*6+2]=(byte)(vl>>16);
            pcm[i*6+3]=(byte)vr;pcm[i*6+4]=(byte)(vr>>8);pcm[i*6+5]=(byte)(vr>>16);}
        h.runEncode(rate,N,320,pcm);
    }
}
