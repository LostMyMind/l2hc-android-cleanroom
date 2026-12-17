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

/* Dump Huawei low-rate gain search loop at 0x204c0 ( cmp w8,#0x17 ).
 * For each iteration: w8=gain, w27=accumulated bits, threshold=[state+0xec]+[sp+0x14].
 * Args: so pcm rate N br frames */
public class LoGainSearchHook extends AbstractJni {
    private final AndroidEmulator emulator;
    private final com.github.unidbg.Module module;
    private final UnidbgPointer buf, inPcm, outPcm;
    private int frame; private long base; private long state;
    private int nDump;
    public LoGainSearchHook(String so) {
        emulator = AndroidEmulatorBuilder.for64Bit().setProcessName("com.h.lgshook")
            .addBackendFactory(new Unicorn2Factory(true)).build();
        Memory m = emulator.getMemory(); m.setLibraryResolver(new AndroidResolver(23));
        module = emulator.loadLibrary(new File(so), true); base = module.base;
        buf=m.malloc(0x40000,true).getPointer(); inPcm=m.malloc(0x40000,true).getPointer(); outPcm=m.malloc(0x40000,true).getPointer();
    }
    long rb(com.github.unidbg.arm.backend.Backend b,int r){return b.reg_read(r).longValue();}
    public void hooks(){
        emulator.getBackend().hook_add_new(new com.github.unidbg.arm.backend.CodeHook(){
            public void hook(com.github.unidbg.arm.backend.Backend b,long a,int s,Object u){
                long off=a-base;
                if(off!=0x204c0L && off!=0x201f8L && off!=0x20220L && off!=0x2033cL && off!=0x20374L && off!=0x203a4L) return;
                if(frame>1 || nDump>200) return;
                try{
                    int w27=(int)(rb(b,Arm64Const.UC_ARM64_REG_W27)&0xffffffffL);
                    long fp=rb(b,Arm64Const.UC_ARM64_REG_FP);   // x29
                    UnidbgPointer fr=emulator.getMemory().pointer(fp);
                    int gain=fr.getShort(-0x5c)&0xffff;
                    long stptr=fr.getLong(-0x58);
                    UnidbgPointer st=emulator.getMemory().pointer(stptr);
                    int sec=(st!=null)?st.getInt(0xec):0;
                    long sp=rb(b,Arm64Const.UC_ARM64_REG_SP);
                    int sp14=emulator.getMemory().pointer(sp).getInt(0x14);
                    if(off==0x204c0L) System.out.printf("LGSH F%d @LOOP gain=%d bits=%d sec=%d thr=%d%n", frame, gain, w27, sec, sec+sp14);
                    else { int gw=(int)(rb(b,Arm64Const.UC_ARM64_REG_W8)&0xffffffff); int g9=(int)(rb(b,Arm64Const.UC_ARM64_REG_W9)&0xffffffff); System.out.printf("LGSH F%d @0x%x w8=%d w9=%d%n", frame, off, gw, g9); }
                    nDump++;
                }catch(Throwable t){System.out.println("LGSH ERR "+t);}
            }
            public void onAttach(com.github.unidbg.arm.backend.UnHook u){} public void detach(){}
        }, base+0x201f8L, base+0x20514L, null);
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
        LoGainSearchHook h=new LoGainSearchHook(a[0]);h.hooks();
        h.run(a[1],Integer.parseInt(a[2]),Integer.parseInt(a[3]),Integer.parseInt(a[4]),Integer.parseInt(a[5]));
        h.emulator.close();
    }
}
