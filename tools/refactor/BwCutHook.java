package com.github.unidbg.l2hc;
import com.github.unidbg.*;
import com.github.unidbg.arm.backend.Unicorn2Factory;
import com.github.unidbg.linux.android.AndroidEmulatorBuilder;
import com.github.unidbg.linux.android.AndroidResolver;
import com.github.unidbg.linux.android.dvm.AbstractJni;
import com.github.unidbg.memory.Memory;
import com.github.unidbg.pointer.UnidbgPointer;
import com.github.unidbg.Symbol;
import java.io.File;
import java.nio.file.*;
/* Hook BandwidthLimit (0x1f9fc): on entry dump state+0xf0 (bandwidth cutoff written
 * at 0x1fa14) after Apply. Also dump codec-mode-ish fields 0x18,0xf2,0xf4.
 * args: so pcm br [frames] */
public class BwCutHook extends AbstractJni {
    private final AndroidEmulator emulator; private final com.github.unidbg.Module module;
    private final UnidbgPointer buf,inPcm,outPcm; private int frame; private long base;
    private long state=0;
    public BwCutHook(String so) {
        emulator = AndroidEmulatorBuilder.for64Bit().setProcessName("com.h.bwcut")
            .addBackendFactory(new Unicorn2Factory(true)).build();
        Memory m = emulator.getMemory(); m.setLibraryResolver(new AndroidResolver(23));
        module = emulator.loadLibrary(new File(so), true); base=module.base;
        buf=m.malloc(0x40000,true).getPointer(); inPcm=m.malloc(0x40000,true).getPointer(); outPcm=m.malloc(0x40000,true).getPointer();
    }
    long rb(com.github.unidbg.arm.backend.Backend b,int r){return b.reg_read(r).longValue();}
    public void hooks(){
        emulator.getBackend().hook_add_new(new com.github.unidbg.arm.backend.CodeHook(){
            public void hook(com.github.unidbg.arm.backend.Backend b,long a,int s,Object u){
                if(a-base!=0x1fa14L) return;   // the strh w2,[x0,#0xf0]
                try{
                    long x0=rb(b,unicorn.Arm64Const.UC_ARM64_REG_X0);
                    int w2=(int)(rb(b,unicorn.Arm64Const.UC_ARM64_REG_W2)&0xffffffffL);
                    UnidbgPointer st=emulator.getMemory().pointer(x0);
                    System.out.printf("BWCU T F%d cutoff_w2=%d state+0xf0(before)=%d +0x18=%d +0xf2=%d +0xf4=%d +0x4=%d +0x8=%d +0xc=%d%n",
                        frame,w2&0xffff, st.getShort(0xf0)&0xffff, st.getShort(0x18)&0xffff,
                        st.getShort(0xf2)&0xffff, st.getInt(0xf4), st.getShort(4), st.getShort(8), st.getShort(0xc));
                }catch(Throwable t){System.out.println("ERR "+t);}
            }
            public void onAttach(com.github.unidbg.arm.backend.UnHook u){} public void detach(){}
        }, base+0x1fa14L, base+0x1fa14L, null);
    }
    public void run(String pcm,int rate,int N,int br,int frames)throws Exception{
        UnidbgPointer p=(UnidbgPointer)buf.share(0);
        p.setInt(0,rate);p.setShort(4,(short)24);p.setShort(6,(short)2);p.setShort(8,(short)N);p.setShort(10,(short)br);
        Symbol gs=module.findSymbolByName("AudioL2hcEncGetSize",false);
        Symbol ini=module.findSymbolByName("AudioL2hcEncInit",false);
        Symbol sp=module.findSymbolByName("AudioL2hcEncSetParam",false);
        Symbol ap=module.findSymbolByName("AudioL2hcEncApply",false);
        UnidbgPointer zp=(UnidbgPointer)buf.share(0x100);gs.call(emulator,zp);int sz=zp.getInt(0);
        UnidbgPointer blk=emulator.getMemory().malloc((sz+63)&~63,true).getPointer();
        UnidbgPointer st=(UnidbgPointer)buf.share(0x200);ini.call(emulator,st,blk,sz);
        sp.call(emulator,st.getLong(0),p);state=st.getLong(0);
        UnidbgPointer io=(UnidbgPointer)buf.share(0x300);int per=N*2*3;
        byte[] all=Files.readAllBytes(Paths.get(pcm));
        for(frame=0;frame<frames&&frame*per+per<=all.length;frame++){
            inPcm.write(0,all,frame*per,per);
            io.setLong(0,inPcm.peer);io.setInt(8,per);io.setLong(0x10,outPcm.peer);io.setInt(0x18,0x10000);
            ap.call(emulator,state,io).intValue();
            if(frame>=2) break;
        }
    }
    public static void main(String[] a)throws Exception{
        BwCutHook h=new BwCutHook(a[0]);h.hooks();
        h.run(a[1],96000,960,Integer.parseInt(a[2]),3);h.emulator.close();
    }
}
