package com.github.unidbg.l2hc;
import com.github.unidbg.*; import com.github.unidbg.arm.backend.*; import com.github.unidbg.arm.backend.Unicorn2Factory;
import com.github.unidbg.linux.android.*; import com.github.unidbg.linux.android.dvm.AbstractJni;
import com.github.unidbg.memory.Memory; import com.github.unidbg.pointer.UnidbgPointer;
import unicorn.Arm64Const; import java.io.File; import java.nio.file.*; import java.util.*;
/** For each frame, capture config base at UpdateBandIdAndSF entry (x0), then log all writes
 *  to config+0x1098 (header gain field) and config+0x109a/0x109c with PC+value. */
public class GainWriteHook3 extends AbstractJni {
 private final AndroidEmulator emulator; private final com.github.unidbg.Module module; private long base; private int frame=0; private long cfg=0;
 private final TreeMap<Long,Integer> pcCount=new TreeMap<>();
 private final UnidbgPointer buf,inPcm,outPcm;
 public GainWriteHook3(String so){emulator=AndroidEmulatorBuilder.for64Bit().setProcessName("com.h.gwh3").addBackendFactory(new Unicorn2Factory(true)).build(); Memory m=emulator.getMemory(); m.setLibraryResolver(new AndroidResolver(23)); module=emulator.loadLibrary(new File(so),true); base=module.base; buf=m.malloc(0x40000,true).getPointer(); inPcm=m.malloc(0x40000,true).getPointer(); outPcm=m.malloc(0x40000,true).getPointer();}
 private static long rb(Backend b,int r){return ((Number)b.reg_read(r)).longValue();}
 public void hooks(){
  long applyEnt=module.findSymbolByName("AudioL2hcEncApply",false).getAddress()-base;
  emulator.getBackend().hook_add_new(new CodeHook(){public void hook(Backend b,long a,int s,Object u){if(a-base==applyEnt){frame++; cfg=0;}}public void onAttach(UnHook h){}public void detach(){}},base+applyEnt,base+applyEnt,null);
  long ubd=module.findSymbolByName("UpdateBandIdAndSF",false).getAddress()-base;
  emulator.getBackend().hook_add_new(new CodeHook(){public void hook(Backend b,long a,int s,Object u){if(a-base!=ubd)return; if(cfg==0){cfg=rb(b,Arm64Const.UC_ARM64_REG_X0);}}public void onAttach(UnHook h){}public void detach(){}},base+ubd,base+ubd,null);
  emulator.getBackend().hook_add_new(new com.github.unidbg.arm.backend.WriteHook(){public void hook(Backend b,long a,int size,long val,Object u){
    if(cfg==0)return; long off=a-(cfg+0x1090);
    if(off>=0&&off<0x20){ long pc=rb(b,Arm64Const.UC_ARM64_REG_PC)-base; pcCount.merge(pc,1,Integer::sum);
      if(frame==3) System.out.println("GW f"+frame+" off=+0x"+Long.toHexString(off)+" pc=0x"+Long.toHexString(pc)+" sz="+size+" val="+val); }
  }public void onAttach(UnHook h){}public void detach(){}},0,0xffffffffffffffffL,null);

  long[] pcs={0x204d8L,0x204dcL,0x204e0L};
  for(final long pc:pcs) emulator.getBackend().hook_add_new(new CodeHook(){public void hook(Backend b2,long a2,int s2,Object u2){if(a2-base!=pc)return;
    long w8=rb(b2,Arm64Const.UC_ARM64_REG_W8)&0xffffffffL; long w9=rb(b2,Arm64Const.UC_ARM64_REG_W9)&0xffffffffL; long w27=rb(b2,Arm64Const.UC_ARM64_REG_W27)&0xffffffffL;
    System.out.println("GH f"+frame+" pc=0x"+Long.toHexString(pc)+" w8="+w8+" w9="+w9+" w27="+w27);
  }public void onAttach(UnHook h){}public void detach(){}},base+pc,base+pc,null);
 }
 public void run(String pcm,int br,int frames)throws Exception{
  UnidbgPointer p=(UnidbgPointer)buf.share(0);p.setInt(0,96000);p.setShort(4,(short)24);p.setShort(6,(short)2);p.setShort(8,(short)960);p.setShort(10,(short)br);
  Symbol gs=module.findSymbolByName("AudioL2hcEncGetSize",false),ini=module.findSymbolByName("AudioL2hcEncInit",false),sp2=module.findSymbolByName("AudioL2hcEncSetParam",false),ap=module.findSymbolByName("AudioL2hcEncApply",false);
  UnidbgPointer zp=(UnidbgPointer)buf.share(0x100);gs.call(emulator,zp);int sz=zp.getInt(0);UnidbgPointer blk=emulator.getMemory().malloc((sz+63)&~63,true).getPointer();UnidbgPointer stp=(UnidbgPointer)buf.share(0x200);ini.call(emulator,stp,blk,sz);sp2.call(emulator,stp.getLong(0),p);
  hooks();UnidbgPointer io=(UnidbgPointer)buf.share(0x300);int per=960*6;byte[] all=Files.readAllBytes(Paths.get(pcm));
  for(int f=0;f<frames&&(f+1)*per<=all.length;f++){inPcm.write(0,all,f*per,per);io.setLong(0,inPcm.peer);io.setInt(8,per);io.setLong(0x10,outPcm.peer);io.setInt(0x18,0x10000);ap.call(emulator,stp.getLong(0),io).intValue();}
  System.out.println("PCCOUNT "+pcCount);
 }
 public static void main(String[] a)throws Exception{GainWriteHook3 h=new GainWriteHook3(a[0]);h.run(a[1],Integer.parseInt(a[2]),Integer.parseInt(a[3]));h.emulator.close();}
}
