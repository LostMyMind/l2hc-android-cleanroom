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
public class L2hcResArgs extends AbstractJni {
    private final AndroidEmulator emulator; private final Module module;
    private final UnidbgPointer buf, inPcm, outPcm; private int n;
    public L2hcResArgs(String soPath) {
        emulator=AndroidEmulatorBuilder.for64Bit().setProcessName("p.res")
            .addBackendFactory(new com.github.unidbg.arm.backend.Unicorn2Factory(true)).build();
        Memory memory=emulator.getMemory(); memory.setLibraryResolver(new AndroidResolver(23));
        module=emulator.loadLibrary(new File(soPath),true);
        buf=memory.malloc(0x20000,true).getPointer(); inPcm=memory.malloc(0x20000,true).getPointer(); outPcm=memory.malloc(0x20000,true).getPointer();
    }
    public void installHooks() {
        IHookZz hz=HookZz.getInstance(emulator);
        hz.wrap(module.findSymbolByName("PackMDCTRes",false), new WrapCallback<HookZzArm64RegisterContext>(){
            public void preCall(Emulator<?> e, HookZzArm64RegisterContext c, HookEntryInfo i){
                n++; if(n>6)return;
                System.out.printf("RESARG#%d x0=%x x1=%x x2=%d x3=%x x4=%x x5=%x x6=%d%n",n,c.getLongArg(0),c.getLongArg(1),c.getIntArg(2),c.getLongArg(3),c.getLongArg(4),c.getLongArg(5),c.getIntArg(6));
            }
            public void postCall(Emulator<?> e, HookZzArm64RegisterContext c, HookEntryInfo i){
                if(n<=6) System.out.println("RESRET#"+n+"="+c.getLongArg(0));
            }
        });
    }
    public void runEncode(int rate,int N,int br,byte[] pcm){
        UnidbgPointer params=(UnidbgPointer)buf.share(0); params.setInt(0,rate);params.setShort(4,(short)24);params.setShort(6,(short)2);params.setShort(8,(short)N);params.setShort(10,(short)br);
        Symbol gs=module.findSymbolByName("AudioL2hcEncGetSize",false),ini=module.findSymbolByName("AudioL2hcEncInit",false),sp=module.findSymbolByName("AudioL2hcEncSetParam",false),ap=module.findSymbolByName("AudioL2hcEncApply",false);
        UnidbgPointer szp=(UnidbgPointer)buf.share(0x100);gs.call(emulator,szp);int sz=szp.getInt(0);
        UnidbgPointer sb=emulator.getMemory().malloc((sz+63)&~63,true).getPointer();UnidbgPointer so=(UnidbgPointer)buf.share(0x200);ini.call(emulator,so,sb,sz);sp.call(emulator,so.getLong(0),params);
        UnidbgPointer io=(UnidbgPointer)buf.share(0x300);inPcm.write(0,pcm,0,pcm.length);io.setLong(0,inPcm.peer);io.setInt(8,pcm.length);io.setLong(0x10,outPcm.peer);io.setInt(0x18,0x10000);ap.call(emulator,so.getLong(0),io);
    }
    public static void main(String[] a)throws Exception{
        L2hcResArgs h=new L2hcResArgs(a[0]);h.installHooks();int rate=96000,N=960;byte[] pcm=new byte[N*2*3];
        for(int i=0;i<N;i++){double t=(double)i/rate;double sl=Math.sin(2*Math.PI*330*t)*0.4+Math.sin(2*Math.PI*2500*t)*0.25;double sr=Math.cos(2*Math.PI*660*t)*0.35+Math.cos(2*Math.PI*1800*t)*0.2;int vl=(int)(sl*8388600),vr=(int)(sr*8388600);pcm[i*6]=(byte)vl;pcm[i*6+1]=(byte)(vl>>8);pcm[i*6+2]=(byte)(vl>>16);pcm[i*6+3]=(byte)vr;pcm[i*6+4]=(byte)(vr>>8);pcm[i*6+5]=(byte)(vr>>16);}
        h.runEncode(rate,N,320,pcm);
    }
}
