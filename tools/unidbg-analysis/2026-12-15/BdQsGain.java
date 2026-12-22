package com.github.unidbg.l2hc;
import com.github.unidbg.*; import com.github.unidbg.arm.backend.*; import com.github.unidbg.arm.backend.Unicorn2Factory;
import com.github.unidbg.linux.android.*; import com.github.unidbg.linux.android.dvm.AbstractJni;
import com.github.unidbg.memory.Memory; import com.github.unidbg.pointer.UnidbgPointer;
import com.github.unidbg.hook.hookzz.*;
import java.io.File; import java.nio.file.*;
/** Hook UpdatePsyQuantScaleQuater: dump BD/QS arrays at exit + current gain (config+0x1098) for frame idx2.
 *  x0=state, x1=sf_array. Use HookZz wrap. */
public class BdQsGain extends AbstractJni {
 private final AndroidEmulator emulator; private final com.github.unidbg.Module module; private long base; private int frame=0; private int cnt=0; private long cfg=0;
 private final UnidbgPointer buf,inPcm,outPcm;
 public BdQsGain(String so){emulator=AndroidEmulatorBuilder.for64Bit().setProcessName("com.h.bqg").addBackendFactory(new Unicorn2Factory(true)).build(); Memory m=emulator.getMemory(); m.setLibraryResolver(new AndroidResolver(23)); module=emulator.loadLibrary(new File(so),true); base=module.base; buf=m.malloc(0x40000,true).getPointer(); inPcm=m.malloc(0x40000,true).getPointer(); outPcm=m.malloc(0x40000,true).getPointer();}
 private String arrS(long p,int n){UnidbgPointer q=emulator.getMemory().pointer(p);StringBuilder s=new StringBuilder();for(int i=0;i<n;i++)s.append((short)(q.share(i*2).getShort(0)&0xffff)).append(",");return s.toString();}
 public void hooks(){
  long applyEnt=module.findSymbolByName("AudioL2hcEncApply",false).getAddress()-base;
  emulator.getBackend().hook_add_new(new CodeHook(){public void hook(Backend b,long a,int s,Object u){if(a-base==applyEnt){frame++; if(frame==3)cnt=0;}}public void onAttach(UnHook h){}public void detach(){}},base+applyEnt,base+applyEnt,null);
  long ubd=module.findSymbolByName("UpdateBandIdAndSF",false).getAddress()-base;
  emulator.getBackend().hook_add_new(new CodeHook(){public void hook(Backend b,long a,int s,Object u){if(a-base==ubd&&cfg==0){cfg=((Number)b.reg_read(unicorn.Arm64Const.UC_ARM64_REG_X0)).longValue();}}public void onAttach(UnHook h){}public void detach(){}},base+ubd,base+ubd,null);
  IHookZz hz=HookZz.getInstance(emulator);
  final long[] xp={0};
  hz.wrap(module.findSymbolByName("UpdatePsyQuantScaleQuater",false), new WrapCallback<HookZzArm64RegisterContext>(){
   public void preCall(Emulator<?> e,HookZzArm64RegisterContext c,HookEntryInfo i){ if(frame!=3||cnt>=40)return; xp[0]=c.getLongArg(0); }
   public void postCall(Emulator<?> e,HookZzArm64RegisterContext c,HookEntryInfo i){
     if(frame!=3||cnt>=40)return;
     int gain=0; if(cfg!=0){UnidbgPointer cp=emulator.getMemory().pointer(cfg+0x1098); gain=(short)(cp.getShort(0)&0xffff);}
     System.out.println("BQ#"+cnt+" gain="+gain+" cfg="+Long.toHexString(cfg)+" bd_ch0="+arrS(cfg+0x11a0,28)+" qs_ch0="+arrS(cfg+0x11e0,28));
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
 public static void main(String[] a)throws Exception{BdQsGain h=new BdQsGain(a[0]);h.run(a[1],Integer.parseInt(a[2]),Integer.parseInt(a[3]));h.emulator.close();}
}
