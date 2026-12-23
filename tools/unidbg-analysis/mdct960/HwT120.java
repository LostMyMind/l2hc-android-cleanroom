package com.github.unidbg.l2hc;
import com.github.unidbg.*;
import com.github.unidbg.hook.hookzz.*;
import com.github.unidbg.linux.android.*;
import com.github.unidbg.linux.android.dvm.AbstractJni;
import com.github.unidbg.memory.Memory;
import com.github.unidbg.pointer.UnidbgPointer;
import com.github.unidbg.Symbol;
import java.io.File; import java.nio.file.*;
/** Dump TwiddleFFT120X4 inputs/outputs for base=30,90 at F14 (96000/N960/960k). */
public class HwT120 extends AbstractJni {
 private final AndroidEmulator e; private final com.github.unidbg.Module m;
 private long base; private int frame=0, call=0;
 private final UnidbgPointer buf,inPcm,outPcm;
 public HwT120(String so){
  e=AndroidEmulatorBuilder.for64Bit().setProcessName("com.h.t120").addBackendFactory(new com.github.unidbg.arm.backend.Unicorn2Factory(true)).build();
  Memory mm=e.getMemory(); mm.setLibraryResolver(new AndroidResolver(23));
  m=e.loadLibrary(new File(so),true); base=m.base;
  buf=mm.malloc(0x40000,true).getPointer(); inPcm=mm.malloc(0x40000,true).getPointer(); outPcm=mm.malloc(0x40000,true).getPointer();
 }
 public void hooks(){
  long ae=m.findSymbolByName("AudioL2hcEncApply",false).getAddress()-base;
  e.getBackend().hook_add_new(new com.github.unidbg.arm.backend.CodeHook(){
   public void hook(com.github.unidbg.arm.backend.Backend b,long a,int s,Object u){if(a-base==ae){frame++;call=0;}}
   public void onAttach(com.github.unidbg.arm.backend.UnHook h){} public void detach(){}
  },base+ae,base+ae,null);
  IHookZz hz=HookZz.getInstance(e);
  hz.wrap(m.findSymbolByName("TwiddleFFT120X4",false), new WrapCallback<HookZzArm64RegisterContext>(){
   int cnt, g; long p2,p3,p4,p5,p6;
   public void preCall(Emulator<?> em,HookZzArm64RegisterContext c,HookEntryInfo i){
    int k=call++; cnt=(int)(c.getLongArg(0)&0xffff); g=(int)(c.getLongArg(1)&0xffff);
    if(frame!=15 || cnt!=1 || (g!=30 && g!=90)) return;
    p2=c.getLongArg(2); p3=c.getLongArg(3); p4=c.getLongArg(4); p5=c.getLongArg(5); p6=c.getLongArg(6);
    StringBuilder sb=new StringBuilder();
    sb.append("IN g="+g+" tr=");
    for(int j=0;j<4;j++) sb.append(String.format("%017x,",Double.doubleToRawLongBits(e.getMemory().pointer(p2).getDouble(j*8))));
    sb.append(" ti=");
    for(int j=0;j<4;j++) sb.append(String.format("%017x,",Double.doubleToRawLongBits(e.getMemory().pointer(p3).getDouble(j*8))));
    for(int m=0;m<4;m++){
      sb.append(" x"+m+"=");
      sb.append(String.format("%08x,%08x,",Float.floatToRawIntBits(e.getMemory().pointer(p4).getFloat((g+120*m)*4)),
                                             Float.floatToRawIntBits(e.getMemory().pointer(p5).getFloat((g+120*m)*4))));
    }
    try{Files.write(Paths.get("/tmp/hwt120_in_g"+g+".txt"),sb.toString().getBytes());}catch(Exception ex){}
   }
   public void postCall(Emulator<?> em,HookZzArm64RegisterContext c,HookEntryInfo i){
    if(frame!=15 || cnt!=1 || (g!=30 && g!=90)) return;
    StringBuilder sb=new StringBuilder();
    // out layout: str s at x6 + g*8 + m*0x3c0 (960 bytes = 240 floats = 120 complex*2?) +1
    for(int m=0;m<4;m++){
      long off=p6 + g*8L + m*0x3c0L;
      sb.append(String.format("o%d=%08x,%08x,",m,Float.floatToRawIntBits(e.getMemory().pointer(off).getFloat(0)),
                              Float.floatToRawIntBits(e.getMemory().pointer(off+4).getFloat(0))));
    }
    try{Files.write(Paths.get("/tmp/hwt120_out_g"+g+".txt"),sb.toString().getBytes());}catch(Exception ex){}
   }
  });
 }
 public void run(String pcm,int br,int frames)throws Exception{
  UnidbgPointer p=(UnidbgPointer)buf.share(0);p.setInt(0,96000);p.setShort(4,(short)24);p.setShort(6,(short)2);p.setShort(8,(short)960);p.setShort(10,(short)br);
  Symbol gs=m.findSymbolByName("AudioL2hcEncGetSize",false),ini=m.findSymbolByName("AudioL2hcEncInit",false),sp=m.findSymbolByName("AudioL2hcEncSetParam",false),ap=m.findSymbolByName("AudioL2hcEncApply",false);
  UnidbgPointer zp=(UnidbgPointer)buf.share(0x100);gs.call(e,zp);int sz=zp.getInt(0);UnidbgPointer blk=e.getMemory().malloc((sz+63)&~63,true).getPointer();UnidbgPointer st=(UnidbgPointer)buf.share(0x200);ini.call(e,st,blk,sz);sp.call(e,st.getLong(0),p);
  hooks();UnidbgPointer io=(UnidbgPointer)buf.share(0x300);int per=960*6;byte[] all=Files.readAllBytes(Paths.get(pcm));
  for(int fi=0;fi<frames&&(fi+1)*per<=all.length;fi++){inPcm.write(0,all,fi*per,per);io.setLong(0,inPcm.peer);io.setInt(8,per);io.setLong(0x10,outPcm.peer);io.setInt(0x18,0x10000);ap.call(e,st.getLong(0),io).intValue();}
 }
 public static void main(String[] a)throws Exception{HwT120 h=new HwT120(a[0]);h.run(a[1],Integer.parseInt(a[2]),Integer.parseInt(a[3]));h.e.close();}
}
