package com.github.unidbg.l2hc;
import com.github.unidbg.*; import com.github.unidbg.arm.backend.*; import com.github.unidbg.arm.backend.Unicorn2Factory;
import com.github.unidbg.linux.android.*; import com.github.unidbg.linux.android.dvm.AbstractJni;
import com.github.unidbg.memory.Memory; import com.github.unidbg.pointer.UnidbgPointer;
import unicorn.Arm64Const; import java.io.File; import java.nio.file.*;
/** At GetScaleFactor band loop 0x1d180: x19=out, x20=startTab, x21=limitTab, x22=spec.
 *  Dump the call whose out matches the packed buffer (value 14 at band6 => out+12). */
public class PackedSf2 extends AbstractJni {
 private final AndroidEmulator emulator; private final com.github.unidbg.Module module; private long base; private int frame=0; private int cnt=0;
 private final UnidbgPointer buf,inPcm,outPcm;
 public PackedSf2(String so){emulator=AndroidEmulatorBuilder.for64Bit().setProcessName("com.h.psf2").addBackendFactory(new Unicorn2Factory(true)).build(); Memory m=emulator.getMemory(); m.setLibraryResolver(new AndroidResolver(23)); module=emulator.loadLibrary(new File(so),true); base=module.base; buf=m.malloc(0x40000,true).getPointer(); inPcm=m.malloc(0x40000,true).getPointer(); outPcm=m.malloc(0x40000,true).getPointer();}
 private static long rb(Backend b,int r){return ((Number)b.reg_read(r)).longValue();}
 private String arrS(long p,int n){UnidbgPointer q=emulator.getMemory().pointer(p);StringBuilder s=new StringBuilder();for(int i=0;i<n;i++)s.append((short)(q.share(i*2).getShort(0)&0xffff)).append(",");return s.toString();}
 private String arrF(long p,int n){UnidbgPointer q=emulator.getMemory().pointer(p);StringBuilder s=new StringBuilder();for(int i=0;i<n;i++)s.append(String.format("%.1f,",q.share(i*4).getFloat(0)));return s.toString();}
 public void hooks(){
  long applyEnt=module.findSymbolByName("AudioL2hcEncApply",false).getAddress()-base;
  emulator.getBackend().hook_add_new(new CodeHook(){public void hook(Backend b,long a,int s,Object u){if(a-base==applyEnt){frame++; if(frame==3)cnt=0;}}public void onAttach(UnHook h){}public void detach(){}},base+applyEnt,base+applyEnt,null);
  emulator.getBackend().hook_add_new(new CodeHook(){public void hook(Backend b,long a,int s,Object u){
    if(a-base!=0x1d180L||frame!=3)return;
    // dump only first band entry of each GetScaleFactor call (x23==0)
    long x23=rb(b,Arm64Const.UC_ARM64_REG_X23)&0xffffffffL;
    if(x23!=0)return;
    long out=rb(b,Arm64Const.UC_ARM64_REG_X19), start=rb(b,Arm64Const.UC_ARM64_REG_X20), lim=rb(b,Arm64Const.UC_ARM64_REG_X21), spec=rb(b,Arm64Const.UC_ARM64_REG_X22);
    if(cnt==16){System.out.println("PSF16 FULLSPEC="+arrF(spec,960)+" out="+Long.toHexString(out));} else System.out.println("PSF#"+cnt+" out="+Long.toHexString(out));
    cnt++;
  }public void onAttach(UnHook h){}public void detach(){}},base+0x1d180L,base+0x1d180L,null);
 }
 public void run(String pcm,int br,int frames)throws Exception{
  UnidbgPointer p=(UnidbgPointer)buf.share(0);p.setInt(0,96000);p.setShort(4,(short)24);p.setShort(6,(short)2);p.setShort(8,(short)960);p.setShort(10,(short)br);
  Symbol gs=module.findSymbolByName("AudioL2hcEncGetSize",false),ini=module.findSymbolByName("AudioL2hcEncInit",false),sp2=module.findSymbolByName("AudioL2hcEncSetParam",false),ap=module.findSymbolByName("AudioL2hcEncApply",false);
  UnidbgPointer zp=(UnidbgPointer)buf.share(0x100);gs.call(emulator,zp);int sz=zp.getInt(0);UnidbgPointer blk=emulator.getMemory().malloc((sz+63)&~63,true).getPointer();UnidbgPointer stp=(UnidbgPointer)buf.share(0x200);ini.call(emulator,stp,blk,sz);sp2.call(emulator,stp.getLong(0),p);
  hooks();UnidbgPointer io=(UnidbgPointer)buf.share(0x300);int per=960*6;byte[] all=Files.readAllBytes(Paths.get(pcm));
  for(int f=0;f<frames&&(f+1)*per<=all.length;f++){inPcm.write(0,all,f*per,per);io.setLong(0,inPcm.peer);io.setInt(8,per);io.setLong(0x10,outPcm.peer);io.setInt(0x18,0x10000);ap.call(emulator,stp.getLong(0),io).intValue();}
 }
 public static void main(String[] a)throws Exception{PackedSf2 h=new PackedSf2(a[0]);h.run(a[1],Integer.parseInt(a[2]),Integer.parseInt(a[3]));h.emulator.close();}
}
