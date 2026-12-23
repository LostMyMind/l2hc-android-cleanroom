package com.github.unidbg.l2hc;
import com.github.unidbg.*;
import com.github.unidbg.hook.hookzz.*;
import com.github.unidbg.linux.android.*;
import com.github.unidbg.linux.android.dvm.AbstractJni;
import com.github.unidbg.memory.Memory;
import com.github.unidbg.pointer.UnidbgPointer;
import com.github.unidbg.Symbol;
import java.io.File; import java.nio.file.*;
/** Dump Huawei MdctNeonPreTwiddle input (windowed 1920-float) for F14 at 96000/N960/960kbps. */
public class HwWin960 extends AbstractJni {
 private final AndroidEmulator e; private final com.github.unidbg.Module m;
 private long base; private int frame=0, call=0;
 private final UnidbgPointer buf,inPcm,outPcm;
 public HwWin960(String so){
  e=AndroidEmulatorBuilder.for64Bit().setProcessName("com.h.w960").addBackendFactory(new com.github.unidbg.arm.backend.Unicorn2Factory(true)).build();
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
  Symbol sym=m.findSymbolByName("MdctNeonPreTwiddle",false);
  System.out.println("SYM="+sym);
  IHookZz hz=HookZz.getInstance(e);
  hz.wrap(sym, new WrapCallback<HookZzArm64RegisterContext>(){
   public void preCall(Emulator<?> em,HookZzArm64RegisterContext c,HookEntryInfo i){
    int k=call++;
    if(frame!=15) return;
    long x0=c.getLongArg(0), x1=c.getLongArg(1), x2=c.getLongArg(2);
    System.out.printf("W960 F14 #%d x0=%x x1=%x x2=%x%n",k,x0,x1,x2);
    if(x0<0x10000) return;
    try{
     UnidbgPointer q=e.getMemory().pointer(x0);
     System.out.printf("  x0[0,1,599,600,601,900,1919]=[%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f]%n",
       q.getFloat(0),q.getFloat(4),q.getFloat(599*4),q.getFloat(600*4),q.getFloat(601*4),q.getFloat(900*4),q.getFloat(1919*4));
     StringBuilder sb=new StringBuilder();
     for(int j=0;j<1920;j++) sb.append(String.format("%.9g,",q.getFloat(j*4)));
     Files.write(Paths.get("/tmp/hwwin960_F14_c"+k+".csv"),sb.toString().getBytes());
    }catch(Throwable t){System.out.println("ERR "+t);}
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
 public static void main(String[] a)throws Exception{HwWin960 h=new HwWin960(a[0]);h.run(a[1],Integer.parseInt(a[2]),Integer.parseInt(a[3]));h.e.close();}
}
