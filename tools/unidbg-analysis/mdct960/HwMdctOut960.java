package com.github.unidbg.l2hc;
import com.github.unidbg.*;
import com.github.unidbg.arm.backend.*;
import com.github.unidbg.arm.backend.Unicorn2Factory;
import com.github.unidbg.linux.android.*;
import com.github.unidbg.linux.android.dvm.AbstractJni;
import com.github.unidbg.memory.Memory;
import com.github.unidbg.pointer.UnidbgPointer;
import com.github.unidbg.Symbol;
import unicorn.Arm64Const;
import java.io.File; import java.nio.file.*;
/** Dump Huawei Mdct final output (x19) per channel for F14. */
public class HwMdctOut960 extends AbstractJni {
 private final AndroidEmulator e; private final com.github.unidbg.Module m; private long base;
 private int frame=0, call=0; private long outPtr=0; private int curCh=0;
 private final UnidbgPointer buf,inPcm,outPcm;
 public HwMdctOut960(String so){
  e=AndroidEmulatorBuilder.for64Bit().setProcessName("com.h.mo960").addBackendFactory(new Unicorn2Factory(true)).build();
  Memory mm=e.getMemory(); mm.setLibraryResolver(new AndroidResolver(23));
  m=e.loadLibrary(new File(so),true); base=m.base;
  buf=mm.malloc(0x40000,true).getPointer(); inPcm=mm.malloc(0x40000,true).getPointer(); outPcm=mm.malloc(0x40000,true).getPointer();
 }
 static long rb(Backend b,int r){return ((Number)b.reg_read(r)).longValue();}
 public void hooks(){
  long ae=m.findSymbolByName("AudioL2hcEncApply",false).getAddress()-base;
  long md=m.findSymbolByName("Mdct",false).getAddress()-base;
  e.getBackend().hook_add_new(new CodeHook(){public void hook(Backend b,long a,int s,Object u){if(a-base==ae){frame++;call=0;}}public void onAttach(UnHook h){}public void detach(){}},base+ae,base+ae,null);
  e.getBackend().hook_add_new(new CodeHook(){
   public void hook(Backend b,long a,int s,Object u){if(a-base==md){curCh=call++;outPtr=rb(b,Arm64Const.UC_ARM64_REG_X19);}}
   public void onAttach(UnHook h){}public void detach(){}
  },base+md,base+md,null);
  e.getBackend().hook_add_new(new CodeHook(){
   public void hook(Backend b,long a,int s,Object u){
    if(a-base!=md+0x1676cL||frame!=15) return;
    UnidbgPointer q=e.getMemory().pointer(outPtr); if(q==null) return;
    StringBuilder sb=new StringBuilder();
    for(int j=0;j<960;j++) sb.append(String.format("%08x,",Float.floatToRawIntBits(q.getFloat(j*4))));
    try{Files.write(Paths.get("/tmp/hwmdctout_ch"+curCh+".csv"),sb.toString().getBytes());}catch(Exception ex){}
   }
   public void onAttach(UnHook h){}public void detach(){}
  },base+md+0x1676cL,base+md+0x1676cL,null);
 }
 public void run(String pcm,int br,int frames)throws Exception{
  UnidbgPointer p=(UnidbgPointer)buf.share(0);p.setInt(0,96000);p.setShort(4,(short)24);p.setShort(6,(short)2);p.setShort(8,(short)960);p.setShort(10,(short)br);
  Symbol gs=m.findSymbolByName("AudioL2hcEncGetSize",false),ini=m.findSymbolByName("AudioL2hcEncInit",false),sp=m.findSymbolByName("AudioL2hcEncSetParam",false),ap=m.findSymbolByName("AudioL2hcEncApply",false);
  UnidbgPointer zp=(UnidbgPointer)buf.share(0x100);gs.call(e,zp);int sz=zp.getInt(0);UnidbgPointer blk=e.getMemory().malloc((sz+63)&~63,true).getPointer();UnidbgPointer st=(UnidbgPointer)buf.share(0x200);ini.call(e,st,blk,sz);sp.call(e,st.getLong(0),p);
  hooks();UnidbgPointer io=(UnidbgPointer)buf.share(0x300);int per=960*6;byte[] all=Files.readAllBytes(Paths.get(pcm));
  for(int fi=0;fi<frames&&(fi+1)*per<=all.length;fi++){inPcm.write(0,all,fi*per,per);io.setLong(0,inPcm.peer);io.setInt(8,per);io.setLong(0x10,outPcm.peer);io.setInt(0x18,0x10000);ap.call(e,st.getLong(0),io).intValue();}
 }
 public static void main(String[] a)throws Exception{HwMdctOut960 h=new HwMdctOut960(a[0]);h.run(a[1],Integer.parseInt(a[2]),Integer.parseInt(a[3]));h.e.close();}
}
