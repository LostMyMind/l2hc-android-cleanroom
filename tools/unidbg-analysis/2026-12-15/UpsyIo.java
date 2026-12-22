package com.github.unidbg.l2hc;
import com.github.unidbg.*; import com.github.unidbg.arm.backend.*; import com.github.unidbg.arm.backend.Unicorn2Factory;
import com.github.unidbg.linux.android.*; import com.github.unidbg.linux.android.dvm.AbstractJni;
import com.github.unidbg.memory.Memory; import com.github.unidbg.pointer.UnidbgPointer;
import com.github.unidbg.hook.hookzz.*;
import java.io.File; import java.nio.file.*;
/** Hook UpdatePsyQuantScaleQuater: dump x1 sf input + output BD arrays at cfg+0x1128/0x1168 for frame3. */
public class UpsyIo extends AbstractJni {
 private final AndroidEmulator emulator; private final com.github.unidbg.Module module; private long base; private int frame=0; private int cnt=0; private long cfg=0;
 private final UnidbgPointer buf,inPcm,outPcm;
 public UpsyIo(String so){emulator=AndroidEmulatorBuilder.for64Bit().setProcessName("com.h.uio").addBackendFactory(new Unicorn2Factory(true)).build(); Memory m=emulator.getMemory(); m.setLibraryResolver(new AndroidResolver(23)); module=emulator.loadLibrary(new File(so),true); base=module.base; buf=m.malloc(0x40000,true).getPointer(); inPcm=m.malloc(0x40000,true).getPointer(); outPcm=m.malloc(0x40000,true).getPointer();}
 private String arrS(long p,int n){if(p==0)return "NULL";UnidbgPointer q=emulator.getMemory().pointer(p);StringBuilder s=new StringBuilder();for(int i=0;i<n;i++)s.append((short)(q.share(i*2).getShort(0)&0xffff)).append(",");return s.toString();}
 public void hooks(){
  long applyEnt=module.findSymbolByName("AudioL2hcEncApply",false).getAddress()-base;
  emulator.getBackend().hook_add_new(new CodeHook(){public void hook(Backend b,long a,int s,Object u){if(a-base==applyEnt){frame++; if(frame==3)cnt=0;}}public void onAttach(UnHook h){}public void detach(){}},base+applyEnt,base+applyEnt,null);
  IHookZz hz=HookZz.getInstance(emulator);
  final long[] sfp={0},x0p={0};
  hz.wrap(module.findSymbolByName("UpdatePsyQuantScaleQuater",false), new WrapCallback<HookZzArm64RegisterContext>(){
   public void preCall(Emulator<?> e,HookZzArm64RegisterContext c,HookEntryInfo i){ if(frame!=3||cnt>=40)return; x0p[0]=c.getLongArg(0); sfp[0]=c.getLongArg(1); }
   public void postCall(Emulator<?> e,HookZzArm64RegisterContext c,HookEntryInfo i){
     if(frame!=3||cnt>=40)return;
     long cf=x0p[0]; int gain=(short)(emulator.getMemory().pointer(cf+0x1098).getShort(0)&0xffff);
     System.out.println("UIO#"+cnt+" gain="+gain+" sf="+arrS(sfp[0],28)+" BD0="+arrS(cf+0x1128,28)+" BD1="+arrS(cf+0x1168,28));
     cnt++;
   }
  });
 }
 public void run(String pcm,int br,int frames)throws Exception{
  UnidbgPointer p=(UnidbgPointer)buf.share(0);p.setInt(0,96000);p.setShort(4,(short)24);p.setShort(6,(short)2);p.setShort(8,(short)960);p.setShort(10,(short)br);
  Symbol gs=module.findSymbolByName("AudioL2hcEncGetSize",false),ini=module.findSymbolByName("AudioL2hcEncInit",false),sp2=module.findSymbolByName("AudioL2hcEncSetParam",false),ap=module.findSymbolByName("AudioL2hcEncApply",false);
  UnidbgPointer zp=(UnidbgPointer)buf.share(0x100);gs.call(emulator,zp);int sz=zp.getInt(0);UnidbgPointer blk=emulator.getMemory().malloc((sz+63)&~63,true).getPointer();UnidbgPointer stp=(UnidbgPointer)buf.share(0x200);ini.call(emulator,stp,blk,sz);sp2.call(emulator,stp.getLong(0),p);
  hooks();UnidbgPointer io=(UnidbgPointer)buf.share(0x300);int per=960*6;byte[] all=Files.readAllBytes(Paths.get(pcm));
  for(int f=0;f<frames&&(f+1)*per<=all.length;f++){inPcm.write(0,all,f*per,per);io.setLong(0,inPcm.peer);io.setInt(8,per);io.setLong(0x10,outPcm.peer);io.setInt(0x18,0x10000);ap.call(emulator,stp.getLong(0),io).intValue();}
 }
 public static void main(String[] a)throws Exception{UpsyIo h=new UpsyIo(a[0]);h.run(a[1],Integer.parseInt(a[2]),Integer.parseInt(a[3]));h.emulator.close();}
}
