package com.github.unidbg.l2hc;
import com.github.unidbg.*;
import com.github.unidbg.arm.backend.*;
import com.github.unidbg.arm.backend.Unicorn2Factory;
import com.github.unidbg.linux.android.*; import com.github.unidbg.linux.android.dvm.AbstractJni;
import com.github.unidbg.memory.Memory; import com.github.unidbg.pointer.UnidbgPointer; import com.github.unidbg.Symbol;
import com.github.unidbg.hook.hookzz.*;
import java.io.File; import java.nio.file.*;
/** Dump PackScaleFactor SF arrays for arbitrary rate/N/bitrate/PCM. */
public class Hw48SF extends AbstractJni {
 private final AndroidEmulator e; private final com.github.unidbg.Module m; private long base; private int frame=0, cnt=0;
 private final UnidbgPointer buf,inPcm,outPcm;
 public Hw48SF(String so){
  e=AndroidEmulatorBuilder.for64Bit().setProcessName("com.h.psf48").addBackendFactory(new Unicorn2Factory(true)).build();
  Memory mm=e.getMemory(); mm.setLibraryResolver(new AndroidResolver(23));
  m=e.loadLibrary(new File(so),true); base=m.base;
  buf=mm.malloc(0x40000,true).getPointer(); inPcm=mm.malloc(0x40000,true).getPointer(); outPcm=mm.malloc(0x40000,true).getPointer();
 }
 private String arr(long p,int n){if(p<0x10000)return "NULL";try{UnidbgPointer q=e.getMemory().pointer(p);StringBuilder s=new StringBuilder();for(int i=0;i<n;i++)s.append(q.share(i*2).getShort(0)).append(",");return s.toString();}catch(Throwable t){return "ERR";}}
 public void hooks(){
  long ae=m.findSymbolByName("AudioL2hcEncApply",false).getAddress()-base;
  e.getBackend().hook_add_new(new CodeHook(){public void hook(Backend b,long a,int s,Object u){if(a-base==ae){frame++;cnt=0;}}public void onAttach(UnHook h){}public void detach(){}},base+ae,base+ae,null);
  IHookZz hz=HookZz.getInstance(e);
  hz.wrap(m.findSymbolByName("PackScaleFactor",false), new WrapCallback<HookZzArm64RegisterContext>(){
   public void preCall(Emulator<?> em,HookZzArm64RegisterContext c,HookEntryInfo i){
    if(frame>4)return;
    int k=cnt++;
    System.out.println("PSF F"+(frame-1)+" #"+k+" x0="+arr(c.getLongArg(0),32)+" x1="+arr(c.getLongArg(1),32));
   }
   public void postCall(Emulator<?> em,HookZzArm64RegisterContext c,HookEntryInfo i){}
  });
 }
 public void run(String pcm,int rate,int N,int br,int frames)throws Exception{
  UnidbgPointer p=(UnidbgPointer)buf.share(0);p.setInt(0,rate);p.setShort(4,(short)24);p.setShort(6,(short)2);p.setShort(8,(short)N);p.setShort(10,(short)br);
  Symbol gs=m.findSymbolByName("AudioL2hcEncGetSize",false),ini=m.findSymbolByName("AudioL2hcEncInit",false),sp=m.findSymbolByName("AudioL2hcEncSetParam",false),ap=m.findSymbolByName("AudioL2hcEncApply",false);
  UnidbgPointer zp=(UnidbgPointer)buf.share(0x100);gs.call(e,zp);int sz=zp.getInt(0);UnidbgPointer blk=e.getMemory().malloc((sz+63)&~63,true).getPointer();UnidbgPointer st=(UnidbgPointer)buf.share(0x200);ini.call(e,st,blk,sz);sp.call(e,st.getLong(0),p);
  hooks();UnidbgPointer io=(UnidbgPointer)buf.share(0x300);int per=N*6;byte[] all=Files.readAllBytes(Paths.get(pcm));
  for(int fi=0;fi<frames&&(fi+1)*per<=all.length;fi++){inPcm.write(0,all,fi*per,per);io.setLong(0,inPcm.peer);io.setInt(8,per);io.setLong(0x10,outPcm.peer);io.setInt(0x18,0x10000);ap.call(e,st.getLong(0),io).intValue();}
 }
 public static void main(String[] a)throws Exception{Hw48SF h=new Hw48SF(a[0]);h.run(a[1],Integer.parseInt(a[2]),Integer.parseInt(a[3]),Integer.parseInt(a[4]),Integer.parseInt(a[5]));h.e.close();}
}
