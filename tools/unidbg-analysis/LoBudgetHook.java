package com.github.unidbg.l2hc;

import com.github.unidbg.*;
import com.github.unidbg.arm.backend.Unicorn2Factory;
import com.github.unidbg.linux.android.AndroidEmulatorBuilder;
import com.github.unidbg.linux.android.AndroidResolver;
import com.github.unidbg.linux.android.dvm.AbstractJni;
import com.github.unidbg.memory.Memory;
import com.github.unidbg.pointer.UnidbgPointer;
import com.github.unidbg.Symbol;
import unicorn.Arm64Const;
import java.io.File;
import java.nio.file.*;

/* Dump Huawei low-rate tup group budget (x2+4) at entry of the three Sign tup packers.
 * Also dump nbin0 (x2+0) and BD[0..7] from x2+8.
 * args: so pcm rate N br frames */
public class LoBudgetHook extends AbstractJni {
    private final AndroidEmulator emulator;
    private final com.github.unidbg.Module module;
    private final UnidbgPointer buf, inPcm, outPcm;
    private int frame; private long base; private long state; private int nDump;
    public LoBudgetHook(String so) {
        emulator = AndroidEmulatorBuilder.for64Bit().setProcessName("com.h.lobud")
            .addBackendFactory(new Unicorn2Factory(true)).build();
        Memory m = emulator.getMemory(); m.setLibraryResolver(new AndroidResolver(23));
        module = emulator.loadLibrary(new File(so), true); base=module.base;
        buf=m.malloc(0x40000,true).getPointer(); inPcm=m.malloc(0x40000,true).getPointer(); outPcm=m.malloc(0x40000,true).getPointer();
    }
    long rb(com.github.unidbg.arm.backend.Backend b,int r){return b.reg_read(r).longValue();}
    public void hooks(){
        long[] addrs={0x21388L,0x20f90L,0x20b90L};
        String[] names={"P1","P2","P4"};
        for(int k=0;k<addrs.length;k++){
            final long off=addrs[k]; final String nm=names[k];
            emulator.getBackend().hook_add_new(new com.github.unidbg.arm.backend.CodeHook(){
                public void hook(com.github.unidbg.arm.backend.Backend b,long a,int s,Object u){
                    if(a-base!=off) return;
                    try{
                        long x2=rb(b,Arm64Const.UC_ARM64_REG_X2);
                        UnidbgPointer p=emulator.getMemory().pointer(x2);
                        if(p==null){System.out.printf("LOBUD NULL F%d %s%n",frame,nm); return;}
                        int nbin0=p.getInt(0)&0xffff;
                        int budget=p.getInt(4);
                        UnidbgPointer bd=emulator.getMemory().pointer(p.getLong(8));
                        StringBuilder sb=new StringBuilder();
                        if(bd!=null){ for(int i=0;i<32;i++) sb.append(bd.getShort(i*2)&0xffff).append(","); }
                        System.out.printf("LOBUD F%d %s nbin0=%d budget=%d bd=%s%n",frame,nm,nbin0,budget,sb);
                        nDump++;
                    }catch(Throwable t){System.out.println("LOBUD ERR "+t);}
                }
                public void onAttach(com.github.unidbg.arm.backend.UnHook u){} public void detach(){}
            }, base+off, base+off, null);
        }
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
        }
    }
    public static void main(String[] a)throws Exception{
        LoBudgetHook h=new LoBudgetHook(a[0]);h.hooks();
        h.run(a[1],Integer.parseInt(a[2]),Integer.parseInt(a[3]),Integer.parseInt(a[4]),Integer.parseInt(a[5]));
        h.emulator.close();
    }
}
