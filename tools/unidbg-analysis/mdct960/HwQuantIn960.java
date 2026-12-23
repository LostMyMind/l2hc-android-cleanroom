package com.github.unidbg.l2hc;
import com.github.unidbg.*;
import com.github.unidbg.arm.backend.*;
import com.github.unidbg.arm.backend.Unicorn2Factory;
import com.github.unidbg.linux.android.*;
import com.github.unidbg.linux.android.dvm.AbstractJni;
import com.github.unidbg.memory.Memory;
import com.github.unidbg.pointer.UnidbgPointer;
import com.github.unidbg.Symbol;
import com.github.unidbg.hook.hookzz.*;
import java.io.File; import java.nio.file.*;
/** Dump QuantMDCT float input spectrum for F14 at 96000/N960/960kbps. */
public class HwQuantIn960 extends AbstractJni {
 private final AndroidEmulator e; private final com.github.unidbg.Module m; private long base;
 private int frame=0, hit=0;
 private final UnidbgPointer buf,inPcm,outPcm;
 public HwQuantIn960(String so){
  e=AndroidEmulatorBuilder.for64Bit().setProcessName("com.h.qi960").addBackendFactory(new Unicorn2Factory(true)).build();
  Memory mm=e.getMemory(); mm.setLibraryResolver(new AndroidResolver(23));
  m=e.loadLibrary(new File(so),true); base=m.base;
  buf=mm.malloc(0x40000,true).getPointer(); inPcm=mm.malloc(0x40000,true).getPointer(); outPcm=mm.malloc(0x40000,true).getPointer();
 }
 public void hooks(){
  long ae=m.findSymbolByName("AudioL2hcEncApply",false).getAddress()-base;
  e.getBackend().hook_add_new(new CodeHook(){public void hook(Backend b,long a,int s,Object u){if(a-base==ae){frame++;hit=0;}}public void onAttach(UnHook h){}public void detach(){}},base+ae,base+ae,null);
  IHookZz hz=HookZz.getInstance(e);
  hz.wrap(m.findSymbolByName("QuantMDCT",false), new WrapCallback<HookZzArm64RegisterContext>(){
   public void preCall(Emulator<?> em,HookZzArm64RegisterContext c,HookEntryInfo i){
    if(frame!=15) return;
    int k=hit++;
    System.out.printf("QI960 F14 #%d x0=%x x1=%x x2=%x x3=%x x4=%x%n",k,
      c.getLongArg(0),c.getLongArg(1),c.getLongArg(2),c.getLongArg(3),c.getLongArg(4));
    for(int ai=0;ai<4;ai++){
      long p=c.getLongArg(ai);
      if(p<0x10000) continue;
      try{
        UnidbgPointer q=e.getMemory().pointer(p);
        System.out.printf("  a%d [0,58,59,60]=[%.6f,%.6f,%.6f,%.6f]%n",ai,q.getFloat(0),q.getFloat(58*4),q.getFloat(59*4),q.getFloat(60*4));
      }catch(Throwable t){}
    }
   }
   public void postCall(Emulator<?> em,HookZzArm64RegisterContext c,HookEntryInfo i){}
  });
 }
 public void run(String pcm,int br,int frames)throws Exception{
  UnidbgPointer p=(UnidbgPointer)buf.share(0);p.setInt(0,96000);p.setShort(4,(short)24);p.setShort(6,(short)2);p.setShort(8,(short)960);p.setShort(10,(short)br);
  Symbol gs=m.findSymbolByName("AudioL2hcEncGetSize",false),ini=m.findSymbolByName("AudioL2hcEncInit",false),sp=m.findSymbolByName("AudioL2hcEncSetParam",false),ap=m.findSymbolByName("AudioL2hcEncApply",false);
  UnidbgPointer zp=(UnidbgPointer)buf.share(0x100);gs.call(e,zp);int sz=zp.getInt(0);UnidbgPointer blk=e.getMemory().malloc((sz+63)&~63,true).getPointer();UnidbgPointer st=(UnidbgPointer)buf.share(0x200);ini.call(e,st,blk,sz);sp.call(e,st.getLong(0),p);
  hooks();UnidbgPointer io=(UnidbgPointer)buf.share(0x300);int per=960*6;byte[] all=Files.readAllBytes(Paths.get(pcm));
  for(int fi=0;fi<frames&&(fi+1)*per<=all.length;fi++){inPcm.write(0,all,fi*per,per);io.setLong(0,inPcm.peer);io.setInt(8,per);io.setLong(0x10,outPcm.peer);io.setInt(0x18,0x10000);ap.call(e,st.getLong(0),io).intValue();}
 }
 public static void main(String[] a)throws Exception{HwQuantIn960 h=new HwQuantIn960(a[0]);h.run(a[1],Integer.parseInt(a[2]),Integer.parseInt(a[3]));h.e.close();}
}
