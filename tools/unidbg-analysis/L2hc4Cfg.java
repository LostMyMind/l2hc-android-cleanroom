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
public class L2hc4Cfg extends AbstractJni {
    private final AndroidEmulator emulator; private final Module module;
    private final UnidbgPointer buf,inPcm,outPcm;
    private int n=0;
    public L2hc4Cfg(String soPath){
        emulator=AndroidEmulatorBuilder.for64Bit().setProcessName("com.h.c4cfg")
            .addBackendFactory(new com.github.unidbg.arm.backend.Unicorn2Factory(true)).build();
        Memory m=emulator.getMemory(); m.setLibraryResolver(new AndroidResolver(23));
        module=emulator.loadLibrary(new File(soPath),true);
        buf=m.malloc(0x20000,true).getPointer();inPcm=m.malloc(0x20000,true).getPointer();outPcm=m.malloc(0x20000,true).getPointer();
    }
    public void install(){
        IHookZz hz=HookZz.getInstance(emulator);
        final int[] n={0};
        hz.wrap(module.findSymbolByName("CalcPsyScale",false),new WrapCallback<HookZzArm64RegisterContext>(){
            long out=0; int add=0;
            @Override public void preCall(Emulator<?> e,HookZzArm64RegisterContext c,HookEntryInfo i){
                n[0]++; out=c.getLongArg(4); add=c.getIntArg(1)&0xffff;
            }
            @Override public void postCall(Emulator<?> e,HookZzArm64RegisterContext c,HookEntryInfo i){
                if(n[0]>40)return;
                UnidbgPointer p=UnidbgPointer.pointer(e,out);
                if(p==null){System.out.println("PSY#"+n[0]+" NULL");return;}
                StringBuilder sb=new StringBuilder("PSY#"+n[0]+" add="+add+":");
                for(int k=0;k<8;k++)sb.append(p.getShort(k*2)).append(",");
                System.out.println(sb);
            }
        });
    }
    public void run(int rate,int N,int br,byte[] pcm){
        UnidbgPointer p=(UnidbgPointer)buf.share(0);p.setInt(0,rate);p.setShort(4,(short)24);p.setShort(6,(short)2);p.setShort(8,(short)N);p.setShort(10,(short)br);
        Symbol gs=module.findSymbolByName("AudioL2hcEncGetSize",false),ini=module.findSymbolByName("AudioL2hcEncInit",false),sp=module.findSymbolByName("AudioL2hcEncSetParam",false),ap=module.findSymbolByName("AudioL2hcEncApply",false);
        UnidbgPointer zp=(UnidbgPointer)buf.share(0x100);gs.call(emulator,zp);int sz=zp.getInt(0);
        UnidbgPointer blk=emulator.getMemory().malloc((sz+63)&~63,true).getPointer();
        UnidbgPointer st=(UnidbgPointer)buf.share(0x200);ini.call(emulator,st,blk,sz);sp.call(emulator,st.getLong(0),p);
        UnidbgPointer io=(UnidbgPointer)buf.share(0x300);inPcm.write(0,pcm,0,pcm.length);io.setLong(0,inPcm.peer);io.setInt(8,pcm.length);io.setLong(0x10,outPcm.peer);io.setInt(0x18,0x10000);
        int rc=ap.call(emulator,st.getLong(0),io).intValue();
        System.out.println("APPLY rc="+rc+" pack4calls="+n);
    }
    public static void main(String[] a)throws Exception{
        L2hc4Cfg h=new L2hc4Cfg(a[0]);h.install();int rate=96000,N=960;byte[] pcm=new byte[N*2*3];
        for(int i=0;i<N;i++){double t=(double)i/rate;double sl,sr;if(a.length>2&&a[2].equals("2")){sl=Math.sin(2*Math.PI*330*t)*0.4+Math.sin(2*Math.PI*2500*t)*0.25;sr=Math.cos(2*Math.PI*660*t)*0.35+Math.cos(2*Math.PI*1800*t)*0.2;}else{sl=Math.sin(2*Math.PI*440*t)*0.5+Math.sin(2*Math.PI*1200*t)*0.3;sr=Math.cos(2*Math.PI*440*t)*0.5+Math.cos(2*Math.PI*800*t)*0.3;}
            int vl=(int)(sl*8388600),vr=(int)(sr*8388600);pcm[i*6]=(byte)vl;pcm[i*6+1]=(byte)(vl>>8);pcm[i*6+2]=(byte)(vl>>16);pcm[i*6+3]=(byte)vr;pcm[i*6+4]=(byte)(vr>>8);pcm[i*6+5]=(byte)(vr>>16);}
        h.run(rate,N,320,pcm);h.emulator.close();
    }
}
