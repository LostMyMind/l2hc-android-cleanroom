package com.github.unidbg.l2hc;
import com.github.unidbg.*; import com.github.unidbg.arm.backend.*; import com.github.unidbg.arm.backend.Unicorn2Factory;
import com.github.unidbg.linux.android.*; import com.github.unidbg.linux.android.dvm.AbstractJni;
import com.github.unidbg.memory.Memory; import com.github.unidbg.pointer.UnidbgPointer;
import java.io.File; import java.nio.file.*;
import unicorn.Arm64Const;
/** Hook Huawei gain binary-search compare point 0x20310; dump rough acc, threshold, gain, step, margin for frame3(wide F2). */
public class GainBinDump extends AbstractJni {
 private final AndroidEmulator emulator; private final com.github.unidbg.Module module; private long base; private int frame=0; private int hit=0;
 private final UnidbgPointer buf,inPcm,outPcm;
 public GainBinDump(String so){emulator=AndroidEmulatorBuilder.for64Bit().setProcessName("com.h.gbd").addBackendFactory(new Unicorn2Factory(true)).build(); Memory m=emulator.getMemory(); m.setLibraryResolver(new AndroidResolver(23)); module=emulator.loadLibrary(new File(so),true); base=module.base; buf=m.malloc(0x40000,true).getPointer(); inPcm=m.malloc(0x40000,true).getPointer(); outPcm=m.malloc(0x40000,true).getPointer();}
 private long rb(Backend b,int r){return ((Number)b.reg_read(r)).longValue();}
 public void hooks(){
  long applyEnt=module.findSymbolByName("AudioL2hcEncApply",false).getAddress()-base;
  emulator.getBackend().hook_add_new(new CodeHook(){public void hook(Backend b,long a,int s,Object u){if(a-base==applyEnt){frame++; hit=0;}}public void onAttach(UnHook h){}public void detach(){}},base+applyEnt,base+applyEnt,null);
  long cmp=0x20310L;
  emulator.getBackend().hook_add_new(new CodeHook(){public void hook(Backend b,long a,int s,Object u){
    if(a-base!=cmp||frame!=3||hit>=40)return;
    long w22=rb(b,Arm64Const.UC_ARM64_REG_W22)&0xffffffffL;
    long w8=rb(b,Arm64Const.UC_ARM64_REG_W8)&0xffffffffL;
    long w9=rb(b,Arm64Const.UC_ARM64_REG_W9)&0xffffffffL;
    long x29=rb(b,Arm64Const.UC_ARM64_REG_X29);
    long gain=emulator.getMemory().pointer(x29-0x5c).getShort(0)&0xffff;
    long step=(rb(b,Arm64Const.UC_ARM64_REG_W21)&0xffffffffL)>>1;
    System.out.println("GBD hit="+hit+" rough="+w22+" thr="+w8+" margin="+w9+" gain="+gain+" step="+step+" fp="+Long.toHexString(x29));
    hit++;
  }public void onAttach(UnHook h){}public void detach(){}},base+cmp,base+cmp,null);
 }
 public void run(String pcm,int br,int frames)throws Exception{
  UnidbgPointer p=(UnidbgPointer)buf.share(0);p.setInt(0,96000);p.setShort(4,(short)24);p.setShort(6,(short)2);p.setShort(8,(short)960);p.setShort(10,(short)br);
  Symbol gs=module.findSymbolByName("AudioL2hcEncGetSize",false),ini=module.findSymbolByName("AudioL2hcEncInit",false),sp2=module.findSymbolByName("AudioL2hcEncSetParam",false),ap=module.findSymbolByName("AudioL2hcEncApply",false);
  UnidbgPointer zp=(UnidbgPointer)buf.share(0x100);gs.call(emulator,zp);int sz=zp.getInt(0);UnidbgPointer blk=emulator.getMemory().malloc((sz+63)&~63,true).getPointer();UnidbgPointer stp=(UnidbgPointer)buf.share(0x200);ini.call(emulator,stp,blk,sz);sp2.call(emulator,stp.getLong(0),p);
  hooks();UnidbgPointer io=(UnidbgPointer)buf.share(0x300);int per=960*6;byte[] all=Files.readAllBytes(Paths.get(pcm));
  for(int f=0;f<frames&&(f+1)*per<=all.length;f++){inPcm.write(0,all,f*per,per);io.setLong(0,inPcm.peer);io.setInt(8,per);io.setLong(0x10,outPcm.peer);io.setInt(0x18,0x10000);ap.call(emulator,stp.getLong(0),io).intValue();}
 }
 public static void main(String[] a)throws Exception{GainBinDump h=new GainBinDump(a[0]);h.run(a[1],Integer.parseInt(a[2]),Integer.parseInt(a[3]));h.emulator.close();}
}
